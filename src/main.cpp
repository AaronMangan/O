#include "codegen.hpp"
#include "config.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::string toLowerStr(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

fs::path findCaseInsensitivePath(const fs::path& root, const fs::path& relative) {
    fs::path current = root;
    for (const auto& component : relative) {
        fs::path exact = current / component;
        if (fs::exists(exact)) {
            current = exact;
            continue;
        }
        if (!fs::is_directory(current)) return {};

        fs::path match;
        std::string wanted = toLowerStr(component.string());
        for (const auto& entry : fs::directory_iterator(current)) {
            if (toLowerStr(entry.path().filename().string()) != wanted) continue;
            if (!match.empty()) {
                throw std::runtime_error("Ambiguous case-insensitive import component '" +
                                         component.string() + "' in " + current.string());
            }
            match = entry.path();
        }
        if (match.empty()) return {};
        current = match;
    }
    return current;
}

std::vector<fs::path> resolveUseTargets(const o::UseDecl& useDecl,
                                        const fs::path& baseDir,
                                        const fs::path& projectRoot,
                                        const fs::path& sourcePath) {
    std::vector<fs::path> roots;
    if (!baseDir.empty()) roots.push_back(baseDir);
    if (!projectRoot.empty()) roots.push_back(projectRoot);
    roots.push_back(fs::current_path());

    auto isOtherFile = [&sourcePath](const fs::path& candidate) {
        if (candidate.empty() || !fs::is_regular_file(candidate)) return false;
        std::error_code ec;
        bool isSource = fs::equivalent(candidate, sourcePath, ec);
        if (ec) throw std::runtime_error("Could not compare import path: " + ec.message());
        return !isSource;
    };

    std::string exactRel;
    for (size_t i = 0; i < useDecl.pathSegments.size(); ++i) {
        if (i > 0) {
            exactRel += "/";
        }
        exactRel += useDecl.pathSegments[i];
    }

    std::string parentExactRel;
    if (useDecl.pathSegments.size() >= 2) {
        for (size_t i = 0; i + 1 < useDecl.pathSegments.size(); ++i) {
            if (i > 0) {
                parentExactRel += "/";
            }
            parentExactRel += useDecl.pathSegments[i];
        }
    }

    // Prefer a qualified module in any search root over a basename fallback.
    for (const auto& root : roots) {
        fs::path candidate = findCaseInsensitivePath(root, exactRel + ".o");
        if (isOtherFile(candidate)) return {candidate};
    }
    if (!parentExactRel.empty()) {
        for (const auto& root : roots) {
            fs::path candidate = findCaseInsensitivePath(root, parentExactRel + ".o");
            if (isOtherFile(candidate)) return {candidate};
        }
    }
    for (const auto& root : roots) {
        fs::path dirPath = findCaseInsensitivePath(root, exactRel);
        if (!dirPath.empty() && fs::is_directory(dirPath)) {
            std::vector<fs::path> files;
            for (const auto& entry : fs::directory_iterator(dirPath)) {
                if (entry.is_regular_file() && entry.path().extension() == ".o") {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end());
            if (!files.empty()) return files;
        }
    }
    for (const auto& root : roots) {
        fs::path candidate = findCaseInsensitivePath(root, useDecl.pathSegments.back() + ".o");
        if (isOtherFile(candidate)) return {candidate};
    }

    std::ostringstream err;
    err << "Could not resolve 'use " << exactRel << "' at line " << useDecl.line;
    throw std::runtime_error(err.str());
}

void loadProgramWithIncludes(const fs::path& filePath,
                             const fs::path& projectRoot,
                             const o::LanguageConfig& config,
                             std::unordered_set<std::string>& visited,
                             o::Program& merged) {
    std::error_code ec;
    fs::path canonical = fs::weakly_canonical(filePath, ec);
    std::string key = ec ? filePath.lexically_normal().string() : canonical.string();
    if (!visited.insert(key).second) {
        return; // already included
    }

    std::ifstream in(filePath);
    if (!in) {
        throw std::runtime_error("Could not open source file: " + filePath.string());
    }
    std::ostringstream ss;
    ss << in.rdbuf();

    o::Lexer lexer(ss.str(), config);
    std::vector<o::Token> tokens = lexer.tokenize();
    o::Parser parser(std::move(tokens));
    o::Program part = parser.parseProgram();

    fs::path baseDir = filePath.parent_path();
    for (const auto& inc : part.includes) {
        fs::path incPath = baseDir.empty() ? fs::path(inc) : (baseDir / inc);
        if (!fs::exists(incPath) && !projectRoot.empty() && fs::exists(projectRoot / inc)) {
            incPath = projectRoot / inc;
        } else if (!fs::exists(incPath) && fs::exists(inc)) {
            incPath = fs::path(inc);
        }
        loadProgramWithIncludes(incPath, projectRoot, config, visited, merged);
    }

    for (const auto& useDecl : part.uses) {
        auto targets = resolveUseTargets(useDecl, baseDir, projectRoot, filePath);
        for (const auto& target : targets) {
            loadProgramWithIncludes(target, projectRoot, config, visited, merged);
        }
        merged.uses.push_back(useDecl);
    }

    for (auto& ta : part.typeAliases) merged.typeAliases.push_back(std::move(ta));
    for (auto& cls : part.classes) merged.classes.push_back(std::move(cls));
    for (auto& fn : part.functions) merged.functions.push_back(std::move(fn));
    for (auto& st : part.topLevelStmts) merged.topLevelStmts.push_back(std::move(st));
}

void printUsage(const char* prog) {
    std::cerr << "Usage: " << prog << " <input.o> [-o <output>] [-c <config.json>] [--emit-cpp] [-v]\n";
}

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('\'');
    return out;
}

std::string captureCommandOutput(const std::string& command) {
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) return {};
    std::string output;
    char buffer[512];
    while (fgets(buffer, sizeof(buffer), pipe)) {
        output += buffer;
    }
    if (pclose(pipe) != 0) return {};
    return output;
}

std::string trimOutput(std::string value) {
    size_t start = 0;
    while (start < value.size() &&
           std::isspace(static_cast<unsigned char>(value[start]))) {
        ++start;
    }
    size_t end = value.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(start, end - start);
}

fs::path findExistingPath(const std::vector<fs::path>& candidates) {
    for (const auto& candidate : candidates) {
        if (fs::exists(candidate)) return candidate;
    }
    return {};
}

std::vector<fs::path> pathsFromFlags(const std::string& flags,
                                     const std::string& prefix) {
    std::istringstream input(flags);
    std::vector<fs::path> paths;
    std::string flag;
    while (input >> flag) {
        if (flag.rfind(prefix, 0) == 0 && flag.size() > prefix.size()) {
            paths.emplace_back(flag.substr(prefix.size()));
        }
    }
    return paths;
}

void replaceLinkFlagWithArchive(std::string& flags,
                                const std::string& linkFlag,
                                const fs::path& archive) {
    if (archive.empty()) return;
    std::istringstream input(flags);
    std::ostringstream output;
    std::string flag;
    bool first = true;
    while (input >> flag) {
        if (flag == linkFlag) flag = archive.string();
        if (!first) output << ' ';
        output << flag;
        first = false;
    }
    flags = output.str();
}

void appendStaticClientLinkFlags(std::string& extraFlags,
                                 const fs::path& archive,
                                 const std::string& linkMetadata,
                                 const std::string& dynamicLibraryFlag,
                                 const std::string& staticFallback,
                                 const std::string& clientName) {
#if defined(__APPLE__)
    (void)staticFallback;
#endif
    if (linkMetadata.empty()) {
        throw std::runtime_error("Could not read " + clientName +
                                 " linker metadata needed for static linking");
    }

    std::istringstream input(linkMetadata);
    std::vector<std::string> dependencies;
    std::string flag;
    bool foundLibraryFlag = false;
    while (input >> flag) {
        if (flag == dynamicLibraryFlag) {
            foundLibraryFlag = true;
        } else {
            dependencies.push_back(flag);
        }
    }
    if (!foundLibraryFlag) {
        throw std::runtime_error(clientName +
                                 " linker metadata did not include " +
                                 dynamicLibraryFlag);
    }

    if (!archive.empty()) {
        extraFlags += " " + shellQuote(archive.string());
    } else {
#if defined(__APPLE__)
        throw std::runtime_error("Static " + clientName +
                                 " archive was not found");
#else
        extraFlags += " " + staticFallback;
#endif
    }
    for (const auto& dependency : dependencies) {
        extraFlags += " " + shellQuote(dependency);
#if defined(__APPLE__)
        if (dependency.rfind("-L", 0) == 0 && dependency.size() > 2) {
            extraFlags += " " + shellQuote("-Wl,-rpath," + dependency.substr(2));
        }
#endif
    }
#if defined(__APPLE__)
    const std::vector<fs::path> homebrewDependencyDirs = {
        "/opt/homebrew/opt/openssl@4/lib",
        "/opt/homebrew/opt/openssl@3/lib",
        "/opt/homebrew/opt/zstd/lib",
        "/opt/homebrew/opt/zlib-ng-compat/lib",
        "/usr/local/opt/openssl@4/lib",
        "/usr/local/opt/openssl@3/lib",
        "/usr/local/opt/zstd/lib",
        "/usr/local/opt/zlib-ng-compat/lib"
    };
    for (const auto& dir : homebrewDependencyDirs) {
        if (fs::is_directory(dir)) {
            extraFlags += " " + shellQuote("-L" + dir.string()) +
                          " " + shellQuote("-Wl,-rpath," + dir.string());
        }
    }
#endif
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string inputPath;
    std::string outputPath;
    std::string configPath;
    bool emitCppOnly = false;
    bool verbose = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-o" && i + 1 < argc) {
            outputPath = argv[++i];
        } else if (arg == "-c" && i + 1 < argc) {
            configPath = argv[++i];
        } else if (arg == "--emit-cpp") {
            emitCppOnly = true;
        } else if (arg == "-v" || arg == "--verbose") {
            verbose = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Unknown option: " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        } else if (inputPath.empty()) {
            inputPath = arg;
        } else {
            std::cerr << "Unexpected argument: " << arg << "\n";
            return 1;
        }
    }

    if (inputPath.empty()) {
        std::cerr << "Error: No input .o file specified.\n";
        return 1;
    }

    try {
        o::LanguageConfig config = o::LanguageConfig::defaults();
        fs::path projectRoot = fs::current_path();
        if (!configPath.empty()) {
            config = o::LanguageConfig::fromFile(configPath);
            std::error_code ec;
            fs::path absCfg = fs::weakly_canonical(fs::path(configPath), ec);
            if (!ec && !absCfg.parent_path().empty()) {
                projectRoot = absCfg.parent_path();
            }
        } else {
            fs::path foundConfig;
            std::error_code ec;
            fs::path absInput = fs::weakly_canonical(fs::path(inputPath), ec);
            fs::path dir = ec ? fs::path(inputPath).parent_path() : absInput.parent_path();
            while (!dir.empty()) {
                if (fs::exists(dir / "config.json")) {
                    foundConfig = dir / "config.json";
                    break;
                }
                fs::path parent = dir.parent_path();
                if (parent == dir) break;
                dir = parent;
            }
            if (foundConfig.empty() && fs::exists("config.json")) {
                foundConfig = "config.json";
            }
            if (foundConfig.empty()) {
                fs::path exeDir = fs::weakly_canonical(fs::path(argv[0]), ec).parent_path();
                if (!exeDir.empty()) {
                    if (fs::exists(exeDir / "config.json")) {
                        foundConfig = exeDir / "config.json";
                    } else if (fs::exists(exeDir.parent_path() / "config.json")) {
                        foundConfig = exeDir.parent_path() / "config.json";
                    }
                }
            }
            if (!foundConfig.empty()) {
                config = o::LanguageConfig::fromFile(foundConfig.string());
                fs::path absCfg = fs::weakly_canonical(foundConfig, ec);
                if (!ec && !absCfg.parent_path().empty()) {
                    projectRoot = absCfg.parent_path();
                }
            }
        }

        o::Program program;
        std::unordered_set<std::string> visitedFiles;
        loadProgramWithIncludes(fs::path(inputPath), projectRoot, config, visitedFiles, program);
        bool withHttp = std::any_of(program.classes.begin(), program.classes.end(),
                                    [](const o::ClassDecl& cls) {
                                        return cls.ns == "Lib.Http" && cls.name == "HttpServer";
                                    });
        bool withRegex = std::any_of(program.functions.begin(), program.functions.end(),
                                     [](const o::FunctionDecl& fn) {
                                         return fn.ns == "Lib.Regex";
                                     });

        o::CodeGenerator codegen;
        std::string cppCode = codegen.generate(program);

        if (outputPath.empty()) {
            outputPath = fs::path(inputPath).stem().string();
            if (emitCppOnly) outputPath += ".cpp";
        }

        if (emitCppOnly) {
            std::ofstream out(outputPath);
            if (!out) {
                throw std::runtime_error("Could not write output file: " + outputPath);
            }
            out << cppCode;
            return 0;
        }

        fs::path tempCpp = fs::temp_directory_path() /
                           ("o_compile_" + fs::path(inputPath).stem().string() + ".cpp");
        {
            std::ofstream out(tempCpp);
            if (!out) {
                throw std::runtime_error("Could not write temporary C++ file: " + tempCpp.string());
            }
            out << cppCode;
        }

        std::string compiler = "clang++";
        if (const char* cxx = std::getenv("CXX")) {
            if (*cxx) compiler = cxx;
        }

        std::string extraFlags;
        if (withHttp) {
            extraFlags += " -lcurl";
        }
        if (withRegex) {
            std::vector<fs::path> pcre2Headers = {
                "/opt/homebrew/opt/pcre2/include/pcre2.h",
                "/usr/local/opt/pcre2/include/pcre2.h",
                "/opt/homebrew/include/pcre2.h",
                "/usr/local/include/pcre2.h",
                "/usr/include/pcre2.h",
                "/home/linuxbrew/.linuxbrew/opt/pcre2/include/pcre2.h",
                "/home/linuxbrew/.linuxbrew/include/pcre2.h"
            };
            fs::path pcre2Header;
            for (const auto& candidate : pcre2Headers) {
                if (fs::exists(candidate)) {
                    pcre2Header = candidate;
                    break;
                }
            }
            if (pcre2Header.empty()) {
                throw std::runtime_error(
                    "Lib.Regex requires the PCRE2 development headers (pcre2.h)");
            }

            fs::path pcre2Prefix = pcre2Header.parent_path().parent_path();
            std::vector<fs::path> pcre2Archives = {
                pcre2Prefix / "lib/libpcre2-8.a",
                pcre2Prefix / "lib64/libpcre2-8.a",
                "/opt/homebrew/opt/pcre2/lib/libpcre2-8.a",
                "/usr/local/opt/pcre2/lib/libpcre2-8.a",
                "/opt/homebrew/lib/libpcre2-8.a",
                "/usr/local/lib/libpcre2-8.a",
                "/usr/lib/libpcre2-8.a",
                "/usr/lib64/libpcre2-8.a",
                "/usr/lib/x86_64-linux-gnu/libpcre2-8.a",
                "/usr/lib/aarch64-linux-gnu/libpcre2-8.a",
                "/usr/lib/arm-linux-gnueabihf/libpcre2-8.a",
                "/usr/lib/riscv64-linux-gnu/libpcre2-8.a"
            };
            fs::path pcre2Archive;
            for (const auto& candidate : pcre2Archives) {
                if (fs::exists(candidate)) {
                    pcre2Archive = candidate;
                    break;
                }
            }
            if (!pcre2Archive.empty()) {
                extraFlags += " " + shellQuote(pcre2Archive.string());
            } else {
#if defined(__APPLE__)
                throw std::runtime_error(
                    "Lib.Regex requires the static PCRE2 archive libpcre2-8.a");
#else
                extraFlags += " -Wl,-Bstatic -lpcre2-8 -Wl,-Bdynamic";
#endif
            }
            extraFlags += " -I" + shellQuote(pcre2Header.parent_path().string());
        }
        if (cppCode.find("o_db_connect") != std::string::npos) {
            fs::path sqliteHeader = findExistingPath({
                "/opt/homebrew/opt/sqlite/include/sqlite3.h",
                "/opt/homebrew/include/sqlite3.h",
                "/usr/local/opt/sqlite/include/sqlite3.h",
                "/usr/local/include/sqlite3.h",
                "/usr/include/sqlite3.h"
            });
            std::vector<fs::path> sqliteArchives = {
                "/opt/homebrew/opt/sqlite/lib/libsqlite3.a",
                "/usr/local/opt/sqlite/lib/libsqlite3.a",
                "/opt/homebrew/lib/libsqlite3.a",
                "/usr/local/lib/libsqlite3.a",
                "/usr/lib/libsqlite3.a",
                "/usr/lib64/libsqlite3.a",
                "/usr/lib/x86_64-linux-gnu/libsqlite3.a",
                "/usr/lib/aarch64-linux-gnu/libsqlite3.a",
                "/usr/lib/arm-linux-gnueabihf/libsqlite3.a",
                "/usr/lib/riscv64-linux-gnu/libsqlite3.a"
            };
            if (!sqliteHeader.empty()) {
                fs::path prefix = sqliteHeader.parent_path().parent_path();
                sqliteArchives.insert(sqliteArchives.begin(), {
                    prefix / "lib/libsqlite3.a",
                    prefix / "lib64/libsqlite3.a"
                });
                extraFlags += " -I" + shellQuote(sqliteHeader.parent_path().string());
            }
            fs::path sqliteArchive = findExistingPath(sqliteArchives);
            extraFlags += " -DO_HAS_SQLITE";
            if (!sqliteArchive.empty()) {
                extraFlags += " " + shellQuote(sqliteArchive.string());
            } else {
#if defined(__APPLE__)
                throw std::runtime_error(
                    "Lib.Db requires the static SQLite archive libsqlite3.a");
#else
                extraFlags += " -Wl,-Bstatic -lsqlite3 -Wl,-Bdynamic";
#endif
            }
            extraFlags += " -lm";

            std::string mysqlIncludeFlags =
                captureCommandOutput("mysql_config --include 2>/dev/null");
            std::vector<fs::path> mysqlHeaders = {
                "/opt/homebrew/opt/mysql-client/include/mysql/mysql.h",
                "/opt/homebrew/opt/mysql/include/mysql/mysql.h",
                "/opt/homebrew/include/mysql/mysql.h",
                "/usr/local/opt/mysql-client/include/mysql/mysql.h",
                "/usr/local/opt/mysql/include/mysql/mysql.h",
                "/usr/local/include/mysql/mysql.h",
                "/usr/include/mysql/mysql.h"
            };
            for (const auto& includeDir : pathsFromFlags(mysqlIncludeFlags, "-I")) {
                mysqlHeaders.push_back(includeDir / "mysql.h");
            }
            fs::path mysqlHeader = findExistingPath(mysqlHeaders);
            if (!mysqlHeader.empty()) {
                std::string mysqlLinkMetadata =
                    captureCommandOutput("mysql_config --libs 2>/dev/null");
                std::vector<fs::path> mysqlArchives = {
                    "/opt/homebrew/opt/mysql-client/lib/libmysqlclient.a",
                    "/opt/homebrew/opt/mysql/lib/libmysqlclient.a",
                    "/usr/local/opt/mysql-client/lib/libmysqlclient.a",
                    "/usr/local/opt/mysql/lib/libmysqlclient.a",
                    "/opt/homebrew/lib/libmysqlclient.a",
                    "/usr/local/lib/libmysqlclient.a",
                    "/usr/lib/libmysqlclient.a",
                    "/usr/lib64/libmysqlclient.a",
                    "/usr/lib/x86_64-linux-gnu/libmysqlclient.a",
                    "/usr/lib/aarch64-linux-gnu/libmysqlclient.a"
                };
                for (const auto& libDir : pathsFromFlags(mysqlLinkMetadata, "-L")) {
                    mysqlArchives.push_back(libDir / "libmysqlclient.a");
                }
                fs::path mysqlArchive = findExistingPath(mysqlArchives);
                extraFlags += " -DO_HAS_MYSQL -I" +
                              shellQuote(mysqlHeader.parent_path().string());
                appendStaticClientLinkFlags(
                    extraFlags, mysqlArchive, mysqlLinkMetadata, "-lmysqlclient",
                    " -Wl,-Bstatic -lmysqlclient -Wl,-Bdynamic", "MySQL");
            }

            fs::path libpqPcFile = findExistingPath({
                "/opt/homebrew/opt/libpq/lib/pkgconfig/libpq.pc",
                "/usr/local/opt/libpq/lib/pkgconfig/libpq.pc"
            });
            std::string pkgConfigPath;
            if (!libpqPcFile.empty()) {
                pkgConfigPath = libpqPcFile.parent_path().string();
            }
            if (const char* existingPkgConfigPath = std::getenv("PKG_CONFIG_PATH")) {
                if (*existingPkgConfigPath) {
                    if (!pkgConfigPath.empty()) pkgConfigPath += ":";
                    pkgConfigPath += existingPkgConfigPath;
                }
            }
            std::string pkgConfigPrefix = pkgConfigPath.empty()
                ? std::string()
                : "PKG_CONFIG_PATH=" + shellQuote(pkgConfigPath) + " ";
            fs::path pgConfigPath = findExistingPath({
                "/opt/homebrew/opt/libpq/bin/pg_config",
                "/usr/local/opt/libpq/bin/pg_config"
            });
            std::string pgConfigCommand =
                pgConfigPath.empty() ? "pg_config" : shellQuote(pgConfigPath.string());
            std::string pgConfigInclude = trimOutput(captureCommandOutput(
                pgConfigCommand + " --includedir 2>/dev/null"));
            std::string pgCompileFlags =
                captureCommandOutput(pkgConfigPrefix +
                                     "pkg-config --cflags libpq 2>/dev/null");
            std::vector<fs::path> postgresHeaders = {
                "/opt/homebrew/opt/libpq/include/libpq-fe.h",
                "/opt/homebrew/include/libpq-fe.h",
                "/usr/local/opt/libpq/include/libpq-fe.h",
                "/usr/local/include/libpq-fe.h",
                "/usr/include/postgresql/libpq-fe.h"
            };
            if (!pgConfigInclude.empty()) {
                postgresHeaders.emplace_back(fs::path(pgConfigInclude) / "libpq-fe.h");
            }
            for (const auto& includeDir : pathsFromFlags(pgCompileFlags, "-I")) {
                postgresHeaders.push_back(includeDir / "libpq-fe.h");
            }
            fs::path postgresHeader = findExistingPath(postgresHeaders);
            if (!postgresHeader.empty()) {
                std::string postgresLinkMetadata =
                    captureCommandOutput(pkgConfigPrefix +
                                         "pkg-config --static --libs libpq 2>/dev/null");
                std::vector<fs::path> postgresLibraryDirs =
                    pathsFromFlags(postgresLinkMetadata, "-L");
                postgresLibraryDirs.insert(postgresLibraryDirs.begin(), {
                    "/opt/homebrew/opt/libpq/lib",
                    "/usr/local/opt/libpq/lib"
                });
                std::vector<fs::path> postgresOAuthArchives;
                std::vector<fs::path> postgresCommonArchives;
                for (const auto& libDir : postgresLibraryDirs) {
                    postgresOAuthArchives.push_back(libDir / "libpq-oauth.a");
                    postgresCommonArchives.push_back(libDir / "libpgcommon_shlib.a");
                }
                replaceLinkFlagWithArchive(
                    postgresLinkMetadata, "-lpq-oauth",
                    findExistingPath(postgresOAuthArchives));
                replaceLinkFlagWithArchive(
                    postgresLinkMetadata, "-lpgcommon",
                    findExistingPath(postgresCommonArchives));
                std::string pgConfigLib =
                    trimOutput(captureCommandOutput(
                        pgConfigCommand + " --libdir 2>/dev/null"));
                std::vector<fs::path> postgresArchives = {
                    "/opt/homebrew/opt/libpq/lib/libpq.a",
                    "/opt/homebrew/lib/libpq.a",
                    "/usr/local/opt/libpq/lib/libpq.a",
                    "/usr/local/lib/libpq.a",
                    "/usr/lib/libpq.a",
                    "/usr/lib64/libpq.a",
                    "/usr/lib/x86_64-linux-gnu/libpq.a",
                    "/usr/lib/aarch64-linux-gnu/libpq.a"
                };
                if (!pgConfigLib.empty()) {
                    postgresArchives.emplace_back(fs::path(pgConfigLib) / "libpq.a");
                }
                for (const auto& libDir : pathsFromFlags(postgresLinkMetadata, "-L")) {
                    postgresArchives.push_back(libDir / "libpq.a");
                }
                fs::path postgresArchive = findExistingPath(postgresArchives);
                extraFlags += " -DO_HAS_POSTGRES -I" +
                              shellQuote(postgresHeader.parent_path().string());
                appendStaticClientLinkFlags(
                    extraFlags, postgresArchive, postgresLinkMetadata, "-lpq",
                    " -Wl,-Bstatic -lpq -Wl,-Bdynamic", "PostgreSQL");
            }
        }

        std::string cmd = compiler + " -std=c++17 -O2 -Wno-parentheses-equality " +
                          shellQuote(tempCpp.string()) + " -o " + shellQuote(outputPath) + extraFlags;
        if (verbose) {
            std::cout << "[oc] " << cmd << "\n";
        }

        int rc = std::system(cmd.c_str());
        std::error_code ec;
        fs::remove(tempCpp, ec);

        if (rc != 0) {
            std::cerr << "Error: Native compilation failed with exit code " << rc << "\n";
            return 1;
        }

        if (verbose) {
            std::cout << "[oc] Compiled executable: " << outputPath << "\n";
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Compilation error: " << ex.what() << "\n";
        return 1;
    }
}
