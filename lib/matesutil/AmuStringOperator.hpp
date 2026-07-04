/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuStringOperator.hpp
 */
#ifndef __AMU_STRING_OPERATOR_HPP__
#define __AMU_STRING_OPERATOR_HPP__

#include <fstream>
#include <string>
#include <vector>

/**
 * @defgroup  StringOperator
 * @ingroup   Utility
 * @~japanese 文字列操作
 * @~english  String operation
 */

// Namespace for AdvMates utilities
namespace amu
{
    /**
     * @~ Namespace for StringOperator in AdvMates utilities
     */
    namespace string_operator
    {
        //======================================================================
        /**
         * @~japanese 文字列から指定した文字を削除する
         * @param[in,out] result_str 変換前後の文字列
         * @param         mark       取り除く文字
         *
         * @~english  Remove specified character from string
         * @param[in, out] result_str String to be processed
         * @param          mark       Character to be removed
         *
         * @~ @ingroup StringOperator
         */
        inline void getStrippedString(std::string* result_str, const char mark)
        {
            for (std::string::size_type t  = result_str->find(mark);
                 t != std::string::npos; t = result_str->find(mark))
            {
                result_str->erase(t, 1);
            }
        }

        //======================================================================
        /**
         * @~japanese 文字列の末尾から指定した文字を削除する
         * @param[in,out] result_str 変換前後の文字列
         * @param         mark       取り除く文字
         * 
         * @~english  Remove specified character from the end of the string
         * @param[in, out] result_str String to be processed
         * @param          mark       Character to be removed
         */
        inline void getStrippedStringTail(std::string* result_str, char mark)
        {
            while (result_str->back() == mark)
            {
                result_str->pop_back();
            }
        }

        //======================================================================
        /**
         * @~japanese 文字列から指定した文字列を削除する
         * @param[in,out] result_str 処理対象の文字列
         * @param mark               取り除く文字列
         *
         * @~english  Remove specified string from other string
         * @param[in, out] result_str String to be processed
         * @param          mark       String to be removed
         *
         * @~ @ingroup StringOperator
         */
        inline void getStrippedString(
            std::string* result_str, const std::string& mark)
        {

            for (std::string::size_type t  = result_str->find(mark);
                 t != std::string::npos; t = result_str->find(mark))
            {
                result_str->erase(t, mark.size());
            }
        }

        //======================================================================
        /**
         * @~japanese 文字列から指定した文字を削除する．
         *
         * @p marksで指定した文字列に含まれる文字のうちどれか1つにマッチしたら
         * その文字を読み飛ばす
         *
         * @param[in,out] result_str 変換前後の文字列
         * @param         marks      取り除く文字の集合
         *
         * @~english  Remove specified character set from string.
         *
         * If any one of the characters in the specified @p marks is matched,
         * skip this character.
         *
         * @param[in, out] result_str String to be processed
         * @param          marks      Character set to be removed
         *
         * @~ @ingroup StringOperator
         */
        inline void getStrippedStringForEach(
            std::string* result_str, const std::string& marks)
        {
            for (std::string::size_type t  = result_str->find_first_of(marks);
                 t != std::string::npos; t = result_str->find_first_of(marks))
            {
                result_str->erase(t, 1);
            }
        }


        //======================================================================
        /**
         * @~japanese 指定した文字で始まるコメントを読み飛ばす
         * @note 改行なしが前提になっている
         * @param[in,out] result_str   変換前後の文字列
         * @param         comment_mark コメントの開始を表す文字
         *
         * @~english  Skip comments beginning with specified character
         * @note No line breaks are assumed.
         * @param[in,out] result_str   String to be processed
         * @param comment_mark Character indicating comment start
         *
         * @~ @ingroup StringOperator
         */
        inline void getSubstantialString(
            std::string* result_str, const char comment_mark)
        {
            std::string::size_type t = result_str->find(comment_mark);
            if (t != std::string::npos)
            {
                result_str->erase(t);
            }
        }

        //======================================================================
        /**
         * @~japanese 指定した文字で始まるコメントを読み飛ばす
         *
         * @p comment_marksで指定した文字列に含まれる文字のうちどれか1つに
         * マッチしたらそれ以降を読み飛ばす
         *
         * @note 改行なしが前提になっている
         * @param[in,out] result_str    変換前後の文字列
         * @param comment_marks コメントの開始を表す文字の集合
         *
         * @~english  Skip comments beginning with specified character set
         *
         * If any one of the characters in the specified @p marks is matched,
         * skip the rest.
         *
         * @note No line breaks are assumed.
         * @param[in,out] result_str   String to be processed
         * @param comment_marks Character set indicating comment start
         *
         * @~ @ingroup StringOperator
         */
        inline void getSubstantialString(
            std::string* result_str, const std::string& comment_marks)
        {
            std::string::size_type t = result_str->find(comment_marks);
            if (t != std::string::npos)
            {
                result_str->erase(t);
            }
        }

        //======================================================================
        /**
         * @~japanese 文字列を指定した文字で分割する
         * @param[out] result_str 分割後の文字列の集合
         * @param str 分割する文字列
         * @param delimiter 区切り文字
         *
         * @~english  Split string with specified character
         * @param[out] result_str String set after split
         * @param      str        String to be split
         * @param      delimiter  Delimiter
         *
         * @~ @ingroup StringOperator
         */
        inline void getTokens(
            std::vector<std::string>* result_str, const std::string& str,
            const char delimiter)
        {
            result_str->clear();
            std::string::size_type begin = 0;
            std::string::size_type end   = str.find(delimiter, 0);

            if (end != std::string::npos)
            {
                while (end != std::string::npos)
                {
                    (*result_str).push_back(str.substr(begin, end - begin));
                    begin = end + 1;
                    end   = str.find(delimiter, end + 1);
                }
                (*result_str).push_back(str.substr(begin, std::string::npos));
            }
            else
            {
                (*result_str).push_back(str);
            }
        }

        //======================================================================
        /**
         * @~japanese 文字列を指定した文字の集合で分割する
         * @param[out] result_str 分割後の字列の集合
         * @param      str        分割する文字列
         * @param      delimiters 区切り文字の集合
         *
         * @~english  Split string with specified character set
         * @param[out] result_str String after split
         * @param      str        String to be split
         * @param      delimiters Set of delimiters
         *
         * @~ @ingroup StringOperator
         */
        inline void getTokens(
            std::vector<std::string>* result_str, const std::string& str,
            const std::string& delimiters)
        {
            result_str->clear();
            std::string::size_type begin = 0;
            std::string::size_type end   = str.find(delimiters, 0);

            // if found
            if (end != std::string::npos)
            {
                while (end != std::string::npos)
                {
                    (*result_str).push_back(str.substr(begin, end - begin));
                    begin = end + 1;
                    end   = str.find(delimiters, end + 1);
                }
                (*result_str).push_back(str.substr(begin, std::string::npos));
            }
            else
            {
                (*result_str).push_back(str);
            }
        }

        //======================================================================
        /**
         * @~japanese  文字列から不要な部分を削除する
         *
         * \#で始まるコメント行と空白を読み飛ばす
         *
         * @attention
         * ルールは固定されているので，必要があれば関数の中を変更する
         *
         * @param[in,out] result_str 変換前後の文字列
         *
         * @~english  Remove unnecessary parts from string
         *
         * Skip comment lines start with \# and blanks.
         *
         * @attention
         * Rules are fixed, so change definition if necessary.
         *
         * @param[in,out] result_str String to be processed.
         *
         * @~ @ingroup StringOperator
         */
        inline void getAdjustString(std::string* result_str)
        {
            // コメント
            // Comment
            getSubstantialString(result_str, '#');

            // 読み飛ばし
            // Skip
            getStrippedStringForEach(result_str, " \t\n\r\f");
        }

        //======================================================================
        /**
         * @~japanese ファイルの中で不要な行を読み飛ばす
         *
         * @note
         * 関数を抜けたあとにgetlineできるように，有効行を読み込んだあとにその
         * 行を読み込む前の状態に戻している
         *
         * @attention
         * ルールは固定されているので，必要があれば関数の中を変更する
         *
         * @param fin 読み込むファイルストリーム (状態が更新される)
         *
         * @~english  Skip unnecessary lines in file
         *
         * @note
         * Reverts the state before reading after reading valid line, in order
         * to getline() can be used after exiting the function.
         *
         * @attention
         * Rules are fixed, so change definition if necessary.
         *
         * @param fin File stream to be processed (status can be changed)
         *
         * @~ @ingroup StringOperator
         */
        inline void skipEmptyLine(std::ifstream* fin)
        {
            std::ifstream::pos_type pos;
            while (fin->good())
            {
                std::string str;

                // 位置を一時保存
                // Save position temporarily
                pos = fin->tellg();
                getline(*fin, str);
                getAdjustString(&str);
                if (!str.empty())
                {
                    /*
                     * 有効行が見つかれば保存した位置に戻り関数を抜ける
                     *
                     * If valid line is found, return to saved position
                     * and exit function.
                     */
                    fin->seekg(pos);
                    return;
                }
            }
            return;
        }

        //======================================================================
        /**
         * @~japanese ファイルの1行を指定した文字で分割する
         *
         * コメント行や空行など，有効行でなければ次の行を読む．ファイルの終端に
         * 到達したらfalseを返す．
         *
         * @param fin  読み込むファイルストリーム (更新される)
         * @param[out] result_line 分割前の行
         * @param[out] result_str  分割後の字列の集合
         * @param      delimiter   区切り文字
         * @return     有効行を処理したかどうか
         *
         * @~english Split line in file by specified character
         *
         * Read next line if the line is not a valid line, such as comment or an
         * empty line. Return false when reached the end of the file.
         *
         * @param fin  File stream to be processed (it can be changed)
         * @param[out] result_line Line before split
         * @param[out] result_str  String after split
         * @param      delimiter   Delimiter
         * @return     Whether to have processed valid line
         *
         * @~ @ingroup StringOperator
         */
        inline bool getTokens(
            std::ifstream* fin, std::string* line,
            std::vector<std::string>* result_str, const char delimiter)
        {
            while (fin->good())
            {
                getline(*fin, *line);
                getAdjustString(line);
                if (line->empty())
                {
                    continue;
                }
                getTokens(result_str, *line, delimiter);
                return true;
            }
            return false;
        }

        //======================================================================
        /**
         * @~japanese ファイルの1行を指定した文字の集合で分割する
         *
         * コメント行や空行など，有効行でなければ次の行を読む．ファイルの終端に
         * 到達したらfalseを返す．
         *
         * @param fin  読み込むファイルストリーム (更新される)
         * @param[outl result_line 分割前の行
         * @param[out] result_str  分割後の字列の集合
         * @param      delimiters  区切り文字の集合
         * @return     有効行を処理したかどうか
         *
         * @~english  Split line in file by specified character set
         *
         * Read next line if the line is not a valid line, such as comment or an
         * empty line. Return false when reached the end of the file.
         *
         * @param fin  File stream to be processed (it can be changed)
         * @param[out] result_line Line before split
         * @param[out] result_str  String after split
         * @param      delimiter   Set of delimiters
         * @return     Whether to have processed valid line
         *
         * @~ @ingroup StringOperator
         */
        inline bool getTokens(
            std::ifstream* fin, std::string* line,
            std::vector<std::string>* result_str, const std::string& delimiters)
        {
            while (fin->good())
            {
                getline(*fin, *line);
                getAdjustString(line);
                if (line->empty())
                {
                    continue;
                }
                getTokens(result_str, *line, delimiters);
                return true;
            }
            return false;
        }

    } // namespace string_operator
} // namespace amu

#endif //__AMU_STRING_OPERATOR_H__
