/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuMatrix3D.hpp
 */
#ifndef __AMU_MATRIX3D_HPP__
#define __AMU_MATRIX3D_HPP__
#include "AmuMatrix.hpp"

// Namespace for AdvMates utilities
namespace amu
{
    // Namespace for Math in AdvMates utilities
    namespace math
    {
        //######################################################################
        /**
         * @~japanese 3x3行列
         * @~english  3x3 matrix
         * @~ @ingroup Math
         */
        class AmuMatrix3D : public AmuMatrix
        {
        public:
            AmuMatrix3D() {}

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
            AmuMatrix3D(
                double x00, double x01, double x02, double x10, double x11,
                double x12, double x20, double x21, double x22);

            ~AmuMatrix3D();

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
            void setEntries(
                double x00, double x01, double x02, double x10, double x11,
                double x12, double x20, double x21, double x22);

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
            double _matrix[3][3];
        };

    } // namespace math
} // namespace amu

#endif //__AMU_MATRIX3D_HPP__

