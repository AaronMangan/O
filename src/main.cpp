#include "codegen.hpp"
#include "config.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <algorithm>
#include <cctype>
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
            extraFlags += " -DO_HAS_SQLITE -lsqlite3";
            if (fs::exists("/opt/homebrew/opt/mysql-client/include/mysql/mysql.h")) {
                extraFlags += " -DO_HAS_MYSQL -I/opt/homebrew/opt/mysql-client/include/mysql -L/opt/homebrew/opt/mysql-client/lib -lmysqlclient";
            } else if (fs::exists("/opt/homebrew/include/mysql/mysql.h")) {
                extraFlags += " -DO_HAS_MYSQL -I/opt/homebrew/include/mysql -L/opt/homebrew/lib -lmysqlclient";
            } else if (fs::exists("/usr/include/mysql/mysql.h")) {
                extraFlags += " -DO_HAS_MYSQL -I/usr/include/mysql -lmysqlclient";
            }
            if (fs::exists("/opt/homebrew/opt/libpq/include/libpq-fe.h")) {
                extraFlags += " -DO_HAS_POSTGRES -I/opt/homebrew/opt/libpq/include -L/opt/homebrew/opt/libpq/lib -lpq";
            } else if (fs::exists("/usr/include/postgresql/libpq-fe.h")) {
                extraFlags += " -DO_HAS_POSTGRES -I/usr/include/postgresql -lpq";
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
