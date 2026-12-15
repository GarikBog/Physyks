#include "Config.h"

#include <cmath>
#include <limits>
#include <set>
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
        std::set<std::string> seen;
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
            double x=0;
            bool ok = (row >> x) && !(row >> extra) && std::isfinite(x) && x>=0 &&
                      seen.insert(key).second;
            auto& m=next.material;
            if (key=="minTriangleArea") next.minTriangleArea=x;
            else if (key == "CatapultaChargeSpeed" && x <= std::numeric_limits<float>::max())
                next.CatapultaChargeSpeed = static_cast<float>(x);
            else if (key=="hardness" && x<=1) m.hardness=float(x);
            else if (key=="strength" && x<=1) m.strength=float(x);
            else if (key=="retention" && x<=1) m.retention=float(x);
            else if (key=="alpha" && x<=180) m.alpha=float(x);
            else if (key=="branchLoss" && x<=1e6) m.branchLoss=float(x);
            else if (key=="seed" && x<=4294967295.0 && x==std::floor(x)) next.seed=unsigned(x);
            else ok=false;
            if (!ok)
            {
                std::cerr << path << ':' << lineNumber << " invalid setting: " << line << '\n';
                return false;
            }

        }

        if (input.bad() || !seen.contains("minTriangleArea"))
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
