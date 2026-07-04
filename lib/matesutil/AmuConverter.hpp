/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuConverter.hpp
 */
#ifndef __AMU_CONVERTER_HPP__
#define __AMU_CONVERTER_HPP__

#include <cassert>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>

/**
 * @defgroup  Utility
 * @~japanese プロジェクト全体から利用される機能を提供する
 * @~english  Provide features used from the entire project
 */

/**
 * @defgroup  Converter
 * @ingroup   Utility
 * @~japanese 型の変換とフォーマット
 * @~english  Type conversion and formatting 
 */

/**
 * @~ Namespace for AdvMates utilities
 */
namespace amu
{
    /**
     * @~ Namespace for Converter in AdvMates utilities 
     */
    namespace converter
    {
        //======================================================================
        /**
         * @~japanese
         * 数値を表す文字列を指定した桁数に整形する
         *
         * @note
         * 桁数が少ない場合は先頭を'0'で埋め，多い場合は末尾から指定の桁数の
         * 文字列を返す．string型からstring型への変換である．
         *
         * @param src  変換元文字列 (数値)
         * @param size 桁数
         * @return     フォーマット済み文字列
         *
         * @todo
         * 用途はIDのフォーマットだけではないので，名前の変更を検討．たとえば
         * formatNumStrなど． 
         *
         * @~english
         * Format string representing number to designated number of digits
         *
         * @note
         * If with fewer digits than @p size, the upper digits are filled with
         * zeros. If with more digits than @p size, return string with the
         * designated number of digits from the end. This is conversion from
         * string to string
         * 
         * @param src  Source string (number)
         * @param size Number of digits
         * @return     Formatted string
         *
         * @~ @ingroup Converter
         */
        inline const std::string formatId(
            const std::string& src, const std::string::size_type size)
        {
            // 変換元が数値であるかチェック
            // Check if the src is a number
            for (std::string::size_type i = 0; i < src.size(); i++)
            {
                assert(isdigit(src[i]));
            }

            if (src.size() < size)
            {
                std::string dst(size - src.size(), '0');
                dst.append(src);
                return dst;
            }
            else if (src.size() == size)
            {
                return src;
            }
            else
            {
                return src.substr(src.size() - size, size);
            }
        }

        //======================================================================
        /**
         * @~japanese formatIdの拡張版
         *
         * GenerateTableの"******"にも対応する
         *
         * @param src  変換元文字列（数値もしくは"******"）
         * @param size 桁数
         * @return     フォーマット済み文字列
         *
         * @~english  Extended version of formatId
         *
         * Extended to support "*****" in GenerateTable.
         *
         * @param src  Source string (number or "******")
         * @param size Number of digits
         * @return     Formatted string
         *
         * @~
         * @see formatId
         * @ingroup Converter
         */
        inline const std::string formatIdExt(
            const std::string& src, const std::string::size_type size)
        {
            if (isdigit(src[0]))
            {
                return formatId(src, size);
            }
            else if (src[0] == '*')
            {
                if (src.size() < size)
                {
                    std::string dst(size - src.size(), '*');
                    dst.append(src);
                    return dst;
                }
                else if (src.size() == size)
                {
                    return src;
                }
                else
                {
                    return src.substr(src.size() - size, size);
                }
            }
            else
            {
                std::cerr << "ERROR: formatIdExt"
                          << " - invalid input string: " << src << std::endl;
                assert(0);
                return src;
            }
        }

        //======================================================================
        /**
         * @~japanese 2つの文字列をフォーマットして昇順に結合する
         *
         * @note
         * 2つの交差点IDから単路部IDを作成するときに使用される
         *
         * @param src1 変換元文字列1
         * @param src2 変換元文字列2
         * @param size それぞれの文字列をフォーマットする際の桁数
         * @return     フォーマット済み文字列
         *
         * @~english  Format and combine two strings in ascending order
         *
         * @note
         * Used that a Section ID is created by two intersection IDs.
         *
         * @param src1 Source string 1
         * @param src2 Source string 2
         * @param size Number of digits to format each string
         * @return     Formatted string
         *
         * @~ @ingroup Converter
         */
        inline const std::string concatIdsInAscendingOrder(
            const std::string& src1, const std::string& src2,
            const std::string::size_type size)
        {
            std::string       dst;
            std::stringstream ss1(src1), ss2(src2);
            int               id1, id2;
            ss1 >> id1;
            ss2 >> id2;
            if (id1 < id2)
            {
                dst = formatId(src1, size) + formatId(src2, size);
            }
            else
            {
                dst = formatId(src2, size) + formatId(src1, size);
            }
            return dst;
        }

        //======================================================================
        /**
         * @~japanese 列挙子を基底型に変換するためのテンプレート関数
         * @~english  Template function to convert enum to underlying type
         */
        template<typename E>
        constexpr typename std::underlying_type<E>::type toUnderlying(E e)
        {
            return static_cast<typename std::underlying_type<E>::type>(e);
        }

    } // namespace converter
} // namespace amu

#endif //__AMU_CONVERTER_HPP__
