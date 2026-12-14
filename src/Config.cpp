#include "Config.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace Game
{
    Config config;

    bool LoadConfig(const std::filesystem::path& path)
    {
        std::ifstream input(path);
        if (!input)
        {
            std::cerr << "Cannot open " << path << '\n';
            return false;
        }

        Config next;
        bool foundArea = false;
        std::string line;
        int lineNumber = 0;
        while (std::getline(input, line))
        {
            ++lineNumber;
            if (lineNumber == 1 && line.starts_with("\xEF\xBB\xBF"))
                line.erase(0, 3);

            std::istringstream row(line.substr(0, line.find_first_of("#;")));
            std::string key, extra;
            if (!(row >> std::ws) || row.eof())
                continue;
            std::getline(row, key, '=');
            key.erase(key.find_last_not_of(" \t") + 1);
            if (key != "minTriangleArea" || foundArea ||
                !(row >> next.minTriangleArea) || (row >> extra) ||
                !std::isfinite(next.minTriangleArea) || next.minTriangleArea < 0)
            {
                std::cerr << path << ':' << lineNumber << " invalid setting: " << line << '\n';
                return false;
            }
            foundArea = true;
        }

        if (input.bad() || !foundArea)
        {
            std::cerr << "Cannot read minTriangleArea in " << path << '\n';
            return false;
        }
        config = next;
        std::clog << "Loaded " << path << ", minTriangleArea = " << config.minTriangleArea << '\n';
        return true;
    }

    bool ReloadConfig()
    {
        return LoadConfig(GAME_CONFIG_PATH);
    }
}
