/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuPriorityQueue.hpp
 */
#ifndef __AMU_PRIORITY_QUEUE_HPP__
#define __AMU_PRIORITY_QUEUE_HPP__

#include <algorithm>
#include <cmath>
#include <vector>

/**
 * @defgroup  Container
 * @ingroup   Utility
 * @~japanese データを保持するコンテナ
 * @~english  Container for storing data
*/

// Namespace for AdvMates utilities
namespace amu
{
    /**
     * @~ Namespace for container in AdvMates utilities
     */
    namespace container
    {
        //######################################################################
        /**
         * @~japanese
         * バイナリヒープによる優先順位付きキュー
         *
         * 要素の追加と根 (優先度の最も高い要素) の取り出し，
         * 木の上下方向に向かった並べ替えをサポートしている．
         *
         * @note
         * makeHeapUp，makeHeapDownに対応する関数があれば
         * std::priority_queueに置き換え可能．
         *
         * @~english
         * Priority queue with binary heap
         *
         * Support adding element, retrieving root element (the element
         * with the highest priority), and sorting up and down the tree.
         *
         * @note
         * If functions corresponding makeHeapUp() and makeHeapDown()
         * are implemented, this container can be replaced with
         * std::priority_queue. 
         *
         * @~ @ingroup container
         */
        template<typename T>
        class AmuPriorityQueue
        {
        public:
            explicit AmuPriorityQueue(bool (*func)(T, T)) : _isPrior(func) {};
            ~AmuPriorityQueue() {};

            //==================================================================
            /**
             * @~japanese キューをクリアする
             * @~english  Clear queue
             */
            void clear()
            {
                _queue.clear();
            };

            //==================================================================
            /**
             * @~japanese 要素を挿入する
             * @~english  Insert element
             */
            void insert(T t)
            {
                _queue.push_back(t);

                // 下から再構成
                // Reconstruct from bottom
                makeHeapUp(_queue.size() - 1);
            };

            //==================================================================
            /**
             * @~japanese
             * 根（最優先の要素）を取り出す
             *
             * @~english
             * Pop root element (the element with highest priority)
             */
            T extractRoot()
            {
                T result = _queue[0];

                // 最後の要素を根にコピーし，オリジナルは消す
                // Copy last element to root, and delete the original
                _queue[0] = _queue[_queue.size() - 1];
                _queue.pop_back();

                // 上から再構成
                // Reconstruct from top
                makeHeapDown(0);

                return result;
            };

            //==================================================================
            /**
             * @~japanese @p n 番目の要素を返す
             * @~english  Get @p n -th element
             */
            T at(int n) const
            {
                return _queue[n];
            };

            //==================================================================
            /**
             * @~japanese @p n 番目の要素から順に上へヒーププロパティを整える
             * @~english  Tune heap properties from @p n -th element upwards
             */
            void makeHeapUp(int n)
            {
                for (int i = n; i > 0;)
                {
                    int parent = floor((i - 1) / 2);
                    if ((*_isPrior)(_queue[i], _queue[parent]))
                    {
                        // 下位の要素の優先度が高い場合はスワップ
                        // Swap if lower element has higher priority
                        std::swap(_queue[parent], _queue[i]);
                    }
                    i = parent;
                }
            };

            //==================================================================
            /**
             * @~japanese @p n 番目の要素から順に下へヒーププロパティを整える
             * @~english  Tune heap properties from @p n -th element downwards
             */
            void makeHeapDown(int n)
            {
                for (unsigned int i = n; i < _queue.size();)
                {
                    unsigned int childLeft  = i * 2 + 1;
                    unsigned int childRight = i * 2 + 2;

                    if (childLeft >= _queue.size())
                    {
                        return;
                    }

                    unsigned int childPrior;
                    if (childRight < _queue.size()
                        && (*_isPrior)(_queue[childRight], _queue[childLeft]))
                    {
                        childPrior = childRight;
                    }
                    else
                    {
                        childPrior = childLeft;
                    }

                    if ((*_isPrior)(_queue[childPrior], _queue[i]))
                    {
                        // 下位の要素の優先度が高い場合はスワップ
                        // Swap if lower element has higher priority
                        std::swap(_queue[childPrior], _queue[i]);
                    }
                    i = childPrior;
                }
            };

            //==================================================================
            /**
             * @~japanese キューが空かどうか
             * @~english  Return whether queue is empty.
             */
            bool empty() const
            {
                return _queue.empty();
            };

            //==================================================================
            /**
             * @~japanese キューのサイズを返す
             * @~english  Return queue size.
             */
            unsigned int size() const
            {
                return _queue.size();
            };

            //==================================================================
        private:
            /**
             * @~japanese キュー本体
             * @~english  Queue body
             */
            std::vector<T> _queue;

            /**
             * @~japanese 優先度を比較するための関数ポインタ
             * @~english  Function pointer to compare priority
             */
            bool (*_isPrior)(T, T);
        };

    } // namespace container
} // namespace amu

#endif //__AMU_PRIORITY_QUEUE_HPP__
