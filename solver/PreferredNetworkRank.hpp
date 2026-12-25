/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_PREFERRED_NETWORK_RANK_HPP
#define EMATES_PREFERRED_NETWORK_RANK_HPP
#include <sstream>
#include <stdexcept>
#include <string>

// 最下層の番号は0だが、希望階層は1以上。INT_MAX は上限指定なしを表す。
// Rank 0 is the base network. Preferences start at 1 and INT_MAX means no cap.
inline int checkedPreferredNetworkRank(int rank)
{
    if (rank < 1)
    {
        throw std::invalid_argument("Preferred network rank must be positive");
    }
    return rank;
}

// 不正な入力は0を返す。設定前に呼出し元で診断する。
// Return zero for invalid input so callers can diagnose it before assignment.
inline int parsePreferredNetworkRank(const std::string& text)
{
    std::istringstream input(text);
    int rank;
    if (!(input >> rank) || !(input >> std::ws).eof() || rank < 1)
    {
        return 0;
    }
    return rank;
}
#endif
