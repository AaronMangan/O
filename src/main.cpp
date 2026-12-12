#include "codegen.hpp"
#include "config.hpp"
#include "lexer.hpp"
#include "parser.hpp"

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

void loadProgramWithIncludes(const fs::path& filePath,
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
        if (!fs::exists(incPath) && fs::exists(inc)) {
            incPath = fs::path(inc);
        }
        loadProgramWithIncludes(incPath, config, visited, merged);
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
        if (!configPath.empty()) {
            config = o::LanguageConfig::fromFile(configPath);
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
            }
        }

        o::Program program;
        std::unordered_set<std::string> visitedFiles;
        loadProgramWithIncludes(fs::path(inputPath), config, visitedFiles, program);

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
