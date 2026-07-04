/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuMatrix2D.cpp
 */
#include "AmuMatrix2D.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace std;
using amu::math::AmuMatrix2D;

//==============================================================================
AmuMatrix2D::AmuMatrix2D(double x00, double x01, double x10, double x11)
{
    _matrix[0][0] = x00;
    _matrix[0][1] = x01;
    _matrix[1][0] = x10;
    _matrix[1][1] = x11;
}

//==============================================================================
AmuMatrix2D::~AmuMatrix2D() {}

//==============================================================================
void AmuMatrix2D::setEntries(double x00, double x01, double x10, double x11)
{
    _matrix[0][0] = x00;
    _matrix[0][1] = x01;
    _matrix[1][0] = x10;
    _matrix[1][1] = x11;
}
//==============================================================================
double AmuMatrix2D::delta() const
{
    return (_matrix[0][0] * _matrix[1][1] - _matrix[0][1] * _matrix[1][0]);
}

//==============================================================================
bool AmuMatrix2D::inverse()
{
    double delta = this->delta();
    if (fabs(delta) < 1.0e-15)
    {
        return false;
    }

    double tmpMatrix[2][2];
    for (int i = 0; i <= 1; i++)
    {
        for (int j = 0; j <= 1; j++)
        {
            tmpMatrix[i][j] = _matrix[i][j];
        }
    }
    _matrix[0][0] = tmpMatrix[1][1] / delta;
    _matrix[0][1] = -tmpMatrix[0][1] / delta;
    _matrix[1][0] = -tmpMatrix[1][0] / delta;
    _matrix[1][1] = tmpMatrix[0][0] / delta;

    return true;
}

//==============================================================================
double AmuMatrix2D::getItem(int i, int j) const
{
    if (0 <= i && i <= 1 && 0 <= j && j <= 1)
    {
        return _matrix[i][j];
    }
    else
    {
        cerr << "ERROR: undefined item (" << i << ", " << j
             << ") at AmuMatrix2D::getItem()." << endl;
        exit(EXIT_FAILURE);
    }
}
