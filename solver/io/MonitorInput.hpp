/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef __MONITOR_INPUT_HPP__
#define __MONITOR_INPUT_HPP__
#include "../Config.hpp"
#include <string>
#include <vector>

// 観測器を生成する前に全4種類の設定を読み込み、重複を検査する。
// Validate all four sets of definitions before installing any monitors.
struct MonitorInput
{
    struct Row
    {
        std::string id;
        std::string from;
        std::string to;
        double      distance = 0;
        ulint       interval = 0;

        bool isUp() const
        {
            return from < to;
        }

        std::string sectionId() const
        {
            return isUp() ? from + to : to + from;
        }
    };

    std::vector<Row> counters;
    std::vector<Row> links;
    std::vector<Row> inflows;
    std::vector<Row> convoys;

    void read();
};

#endif // __MONITOR_INPUT_HPP__
