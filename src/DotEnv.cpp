#include "DotEnv.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <format>
#include <string>

namespace
{

void trimString(std::string & string)
{
    auto first = string.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        string.clear();
        return;
    }
    auto last = string.find_last_not_of(" \t\r\n");
    string = string.substr(first, last - first + 1);
}

void readDotEnvFile(const std::string & path)
{
    std::ifstream file(path);
    if (not file.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(file, line))
    {
        trimString(line);
        if (line.empty() or line[0] == '#') {
            continue;
        }

        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            throw std::runtime_error(std::format("invalid .env line in {}: {}", path, line));
        }

        std::string name = line.substr(0, eq);
        std::string value = line.substr(eq + 1);
        trimString(name);
        trimString(value);

        if (setenv(name.c_str(), value.c_str(), 0) != 0) {
            throw std::runtime_error(std::format("setenv failed for {} (from {})", name, path));
        }
    }
}

} // namespace

namespace RGT::Bot
{

void readDotEnv()
{
    static bool done = false;
    if (done) {
        return;
    }

    static const char * paths[] =
    {
        ".env",
        "../regatta-tracker-main/.env",
        "../../regatta-tracker-main/.env",
    };

    for (const char * path : paths) {
        readDotEnvFile(path);
    }

    done = true;
}

} // namespace RGT::Bot
