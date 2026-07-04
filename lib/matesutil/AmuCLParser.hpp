/* ******************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file AmuCLParser.hpp
 */
#include <algorithm>
#include <deque>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

// Namespace for AdvMates utilities
namespace amu
{
    /**
     * @~ Namespace for CommandlineParser in AdvMates utilities
     */
    namespace commandline_parser
    {
        class AmuCLParser
        {
            //##################################################################
        private:
            /**
             * @~japanese コマンドラインオプションの属性を格納する構造体 
             * @~english  Structure storing properties for a command line option
             */
            struct Option
            {
            public:
                /**
                 * @~japanese オプション名
                 * @~english  Option name
                 */
                const std::string name;

                /**
                 * @~japanese 引数の数
                 * @attention 可変長の引数はサポートされていない
                 * 
                 * @~english  Number of arguments
                 * @attention Variable length arguments are not supported
                 */
                const unsigned int numArgs;

                /**
                 * @~japanese オプションの短い説明
                 * @~english  Short description of options
                 */
                const std::string description;

                /**
                 * @~japanese 処理内容への関数ポインタ
                 * @~english  Function pointer to processing details
                 */
                const void (*processing)(const std::vector<std::string>&);

                //==============================================================
                Option(
                    const std::string& n, unsigned int num,
                    const std::string& desc,
                    const void (*func)(const std::vector<std::string>&))
                    : name(n), numArgs(num), description(desc), processing(func)
                {
                }
            };

        public:
            //==================================================================
            AmuCLParser()
            {
                _opts.clear();
                _shortOpts.clear();
            };

            ~AmuCLParser()
            {
                for (auto itr : _opts)
                {
                    delete itr.second;
                }
                _opts.clear();
                _shortOpts.clear();
            };

            //==================================================================
            /**
             * @~japanese オプションを定義する
             * 
             * @param n オプションの名前
             * @param num 引数の数
             * @param desc 短い説明
             * @param func 処理内容への関数ポインタ
             * 
             * @~english  Define an option
             * 
             * @param n Option name
             * @param num number of arguments
             * @param desc Short description
             * @param func Function pointer to processing details
             */
            void addOption(
                const std::string& shortName, const std::string& longName,
                unsigned int num, const std::string& desc,
                const void (*func)(const std::vector<std::string>&))
            {
                if (shortName != "" && shortName.size() == 1)
                {
                    Option* so = new Option(shortName, num, desc, func);
                    _opts.insert(make_pair(shortName, so));
                    _shortOpts.emplace_back(shortName);
                }
                Option* lo = new Option(longName, num, desc, func);
                _opts.insert(make_pair(longName, lo));
            }

            //==================================================================
            /**
             * @~japanese コマンドライン引数 @p argv をパースする
             * @~english  Parse commandline argument @p argv
             */
            void parseArguments(int argc, char** argv)
            {
                // Clears the stored strings every time the function is called
                _args.clear();

                // Command name
                _args.emplace_back(argv[0]);

                // Commandline arguments following command name
                std::deque<std::string> argStrs;
                for (int i = 1; i < argc; i++)
                {
                    argStrs.emplace_back(argv[i]);
                }

                // Processes the first argument
                // - Subsequent arguments will be processed recursively
                _pushOpt(argStrs);
                // printArguments(std::cout);

                // Validates parsed arguments
                _validateOptions();
            }

        private:
            //==================================================================
            /**
             * @~japanese @p argStrs の先頭の要素をオプションとしてプッシュする
             *
             * @note
             * プッシュするたびにargStrsの先頭の要素をポップし，_pushShortOpt，
             * _pushOptを通じて再帰的に処理する．argStrが空になったら終了する．
             * 
             * @~english Push the head element of @p argStrs as an option
             * @note
             */
            void _pushOpt(std::deque<std::string>& argStrs)
            {
                if (argStrs.empty())
                {
                    return;
                }

                const std::string target = argStrs.front();
                argStrs.pop_front();

                //--------------------------------------------------------------
                // If target starts with single hyphen (-*)
                if (target.size() >= 2 && target[0] == '-' && target[1] != '-')
                {
                    _pushShortOpt(target, argStrs);
                }

                //--------------------------------------------------------------
                // If target starts with double hyphens (--*)
                else if (
                    target.size() >= 3 && target[0] == '-' && target[1] == '-')
                {
                    _pushLongOpt(target, argStrs);
                }

                //--------------------------------------------------------------
                else
                {
                    std::cerr << _args[0] << " - unrecognized argument -- '"
                              << target << "'" << std::endl;
                    exit(EXIT_FAILURE);
                }
            }

            //==================================================================
            /**
             * @~japanese
             * @p target の先頭の文字をショートオプションとして処理する
             *
             * @param argStrs 残りのコマンドライン引数
             *  
             * @~english 
             * @param argStrs
             */
            void _pushShortOpt(
                const std::string& target, std::deque<std::string>& argStrs)
            {
                // Option name
                const std::string optName(1, target[1]);

                // Processes option arguments
                int numArgs = _numShortOptArgs(optName);
                switch (numArgs)
                {
                case -1:
                    std::cerr << _args[0] << " - invalid option -- '" << optName
                              << "'" << std::endl;

                    // Returns the rest of target to argStrs as optname
                    if (target.size() >= 3)
                    {
                        argStrs.emplace_front("-" + target.substr(2));
                    }
                    _pushOpt(argStrs);
                    break;
                case 0:
                    _args.emplace_back(optName);

                    // Returns the rest of target to argStrs as optname
                    if (target.size() >= 3)
                    {
                        argStrs.emplace_front("-" + target.substr(2));
                    }
                    _pushOpt(argStrs);
                    break;
                case 1:
                    _args.emplace_back(optName);

                    // Returns the rest of target to argStrs as the optarg
                    if (target.size() >= 3)
                    {
                        argStrs.emplace_front(target.substr(2));
                    }
                    if (argStrs.empty())
                    {
                        std::cerr << _args[0]
                                  << " - option requires an argument. -- '"
                                  << optName << "'" << std::endl;
                        exit(EXIT_FAILURE);
                    }
                    _pushOptArg(argStrs);
                    break;
                }
            }

            //==================================================================
            /**
             * @~japanese @p target をロングオプションとして処理する
             * @param argStrs 残りのコマンドライン引数
             * 
             * @~english
             * @param argStrs 
             */
            void _pushLongOpt(
                const std::string& target, std::deque<std::string>& argStrs)
            {
                std::string optName;
                std::string optArg;

                // Splits target if it contains '='
                std::string::size_type pos = target.find_first_of('=');
                if (pos != std::string::npos)
                {
                    optName = target.substr(2, pos - 2);
                    optArg  = target.substr(pos + 1);
                }
                else
                {
                    optName = target.substr(2);
                    optArg  = "";
                }
                if (optName.empty())
                {
                    std::cerr << _args[0] << " - option '--=' is ambiguous"
                              << std::endl;
                    exit(EXIT_FAILURE);
                }

                // Processes option arguments
                int numArgs = _numOptArgs(optName);
                switch (numArgs)
                {
                case -1:
                    std::cerr << _args[0] << " - unrecognized option '--"
                              << optName << "'" << std::endl;
                    _pushOpt(argStrs);
                    break;
                case 0:
                    _args.emplace_back(optName);
                    if (!optArg.empty())
                    {
                        std::cerr << _args[0] << " - option '--" << optName
                                  << "' doesn't allow an argument" << std::endl;
                        exit(EXIT_FAILURE);
                    }
                    _pushOpt(argStrs);
                    break;
                case 1:
                    _args.emplace_back(optName);

                    // If '=' is added to a long option without optargs
                    if (pos != std::string::npos && optArg.empty())
                    {
                        std::cerr << _args[0] << " - ambiguous argument '' for "
                                  << target << std::endl;
                        exit(EXIT_FAILURE);
                    }

                    // Returns optArg to argStrs
                    if (!optArg.empty())
                    {
                        argStrs.push_front(optArg);
                    }
                    _pushOptArg(argStrs);
                    break;
                }
            }

            //==================================================================
            /**
             * @~japanese @p argStrs の先頭の要素をオプション引数として処理する
             * @~english  
             */
            void _pushOptArg(std::deque<std::string>& argStrs)
            {
                const std::string str = argStrs.front();
                argStrs.pop_front();
                _args.emplace_back(str);
                _pushOpt(argStrs);
            }

            //==================================================================
            /**
             * @~japanese オプションを有効化する
             * @~english  
             */
            void _validateOptions()
            {
                for (unsigned int i = 1; i < _args.size(); i++)
                {
                    auto itr = _opts.find(_args[i]);
                    if (itr == _opts.end())
                    {
                        std::cerr << _args[0] << " - undefined option -- '"
                                  << _args[i] << "'" << std::endl;
                        continue;
                    }

                    unsigned int numArgs = (*itr).second->numArgs;
                    if (i + numArgs >= _args.size())
                    {
                        std::cerr << _args[0] << " - no argument for "
                                  << _args[i] << std::endl;
                        continue;
                    }

                    // Arguments to be proccessed
                    std::vector<std::string> slice(
                        _args.begin() + i + 1,
                        _args.begin() + i + 1 + (*itr).second->numArgs);
                    (*itr).second->processing(slice);
                    i += (*itr).second->numArgs;
                }
            }

            //==================================================================
            /**
             * @~japanese ショートオプション @p optname の引数の数を戻す
             * @retval -1 該当するショートオプションが存在しない
             * 
             * @~english
             * @retval -1  
             */
            int _numShortOptArgs(const std::string& optname) const
            {
                int numArgs = -1;

                auto itr
                    = std::find(_shortOpts.begin(), _shortOpts.end(), optname);
                if (itr != _shortOpts.end())
                {

                    auto itr_opt = _opts.find(optname);
                    numArgs      = (*itr_opt).second->numArgs;
                }
                return numArgs;
            }

            //==================================================================
            /**
             * @~japanese オプション @p optname の引数の数を戻す
             * @retval -1 該当するショートオプションが存在しない
             *
             * @attention
             * ショートオプションとロングオプションを区別しない．ショート
             * オプションは_numShotOptArgsが呼び出されることを想定している．
             * 
             * @~english
             * @retval -1
             * 
             * @attention  
             */
            int _numOptArgs(const std::string& str) const
            {
                int numArgs = -1;

                auto itr = _opts.find(str);
                if (itr != _opts.end())
                {
                    numArgs = (*itr).second->numArgs;
                }

                return numArgs;
            }

        public:
            //==================================================================
            /**
             * @~japanese 定義済みのオプションを表示する
             * @~english  
             */
            void printOptions(std::ostream& out) const
            {
                out << "Options:" << std::endl;
                for (auto itr : _opts)
                {
                    out << "  {" << itr.second->name << ", "
                        << itr.second->description << ", "
                        << itr.second->numArgs << "}" << std::endl;
                }
            }

            //==================================================================
            /**
             * @~japanese パースした文字列を表示する
             * @~english  
             */
            void printArguments(std::ostream& out) const
            {
                out << "Parsed arguments:" << std::endl;
                for (unsigned int i = 0; i < _args.size(); i++)
                {
                    out << "  _args[" << i << "]: " << _args[i];
                    if (_numShortOptArgs(_args[i]) != -1)
                    {
                        out << " (short option)";
                    }
                    else if (_numOptArgs(_args[i]) != -1)
                    {
                        out << " (long option)";
                    }
                    else
                    {
                        out << " (argument)";
                    }
                    out << std::endl;
                }
            }

            //==================================================================
        private:
            /**
             * @~japanese パースされたコマンドライン引数を格納するコンテナ 
             * @~english  
             */
            std::vector<std::string> _args;

            /**
             * @~japanese 定義されたオプション
             * @~english  
             */
            std::unordered_map<std::string, Option*> _opts;

            /**
             * @~japanese ショートオプションとして有効なお文字の集合
             *
             * @note
             * 使い勝手の良さから char でなく std::string の vector としている．
             * 
             * @~english
             * 
             * @note  
             */
            std::vector<std::string> _shortOpts;
        };
    }
}

