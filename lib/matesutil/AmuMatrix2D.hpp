/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuMatrix2D.hpp
 */
#ifndef __AMU_MATRIX2D_HPP__
#define __AMU_MATRIX2D_HPP__

#include "AmuMatrix.hpp"

// Namespace for AdvMates utilities
namespace amu
{
    // Namespace for Math in AdvMates utilities
    namespace math
    {
        /**
         * @~japanese 2x2行列
         * @~english  2x2 matrix
         * @~ @ingroup Math
         */
        class AmuMatrix2D : public AmuMatrix
        {
        public:
            AmuMatrix2D() {}

            /**
             * @~japanese
             * 各成分を与えて行列を生成する
             *
             * "xij"は(i, j)成分を表す
             *
             * @~english
             * Generate matrix by giving each entry
             *
             * "xij" means (i,j)-entry
             */
            AmuMatrix2D(double x00, double x01, double x10, double x11);

            ~AmuMatrix2D();

            //==================================================================
            /**
             * @~japanese
             * すでにある行列の各成分の値を設定する
             *
             * "xij"は(i, j)成分を表す
             *
             * @~english
             * Set the value of each entry of an existing matrix
             *
             * "xij" means (i,j)-entry
             */
            void setEntries(double x00, double x01, double x10, double x11);

            //==================================================================
            /**
             * @~japanese @name 親クラスの関数のオーバーライド
             * @~english  @name Override functions of parent class
             */
            ///@{
            double delta() const override;
            bool   inverse() override;
            double getItem(int i, int j) const override;

            ///@}

        private:
            /**
             * @~japanese 成分
             * @~english  Entries
             */
            double _matrix[2][2];
        };

    } // namespace math
} // namespace amu

#endif //__AMU_MATRIX2D_HPP__
