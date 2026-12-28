/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file IntersectionBuilder_RDTable.cpp
 */
#include "IntersectionBuilder.hpp"
#include "../RelativeDirectionTable.hpp"
#include <AmuStringOperator.hpp>
#include <AmuVector.hpp>
#include <cassert>
#include <cctype>
#include <cfloat>
#include <iostream>
#include <memory>

using namespace std;
using namespace amu::math;
using amu::string_operator::getTokens;

//======================================================================
RelativeDirectionTable* IntersectionBuilder::_buildRDTableFromFile(
    ifstream* fin)
{
    const unsigned int numNext = _inter->numNexts();
    unique_ptr<RelativeDirectionTableCustom> table(
        new RelativeDirectionTableCustom(numNext));

    // 読み込み前の位置を保存する
    // Save position before loading
    ifstream::pos_type pos = fin->tellg();

    for (unsigned int i = 0; i < numNext; i++)
    {
        string         line;
        vector<string> tokens;
        if (!getTokens(fin, &line, &tokens, ',') || tokens.size() != numNext)
        {
            cerr << "ERROR: file(" << _inter->id()
                 << ".txt), relative direction row " << i + 1
                 << " requires " << numNext << " values, got "
                 << tokens.size() << "." << endl;
            return nullptr;
        }

        for (unsigned int j = 0; j < numNext; j++)
        {
            const RD_t direction = _stoRD(tokens[j]);
            if (direction == RD::NONE || (i == j && direction != RD::BACK))
            {
                cerr << "ERROR: file(" << _inter->id()
                     << ".txt), relative direction row " << i + 1
                     << ", column " << j + 1 << ": expected "
                     << (i == j ? "t on diagonal" : "s, t, l or r")
                     << ", got '" << tokens[j] << "'." << endl;
                return nullptr;
            }
            table->setItem(i, j, direction);
        }
    }

    // 読み込み前の位置に戻す
    // Restore position before loading
    fin->clear();
    fin->seekg(pos);
    return table.release();
}

//======================================================================
RelativeDirectionTable* IntersectionBuilder::_buildDefaultRDTable()
{
    RelativeDirectionTable* tmpRDTable = nullptr;
    unsigned int            numNext    = _inter->numNexts();

    if (numNext == 1)
    {
        tmpRDTable = new RelativeDirectionTableTerminal();
    }
    else if (numNext == 2)
    {
        tmpRDTable = new RelativeDirectionTable2Way();
    }
    else
    {
        /**
         * @todo
         * メモリ節約のため，numNext=3や4のときも可能な限り
         * テンプレを使用すべきか
         */

        /*
         * 単路数によらず角度のみで直進，右左折を決定する．両方向が
         * 直進関係のときのみ相対方向を直進とする．
         *
         * Determine whether going straight or turning left or right
         * based only on angles, regardless of the number of sections.
         * The relative direction is set "RD::STRAIGHT" only when both
         * directions are going straight.
         */
        RelativeDirectionTableCustom* tmpRDTableCustom;
        tmpRDTableCustom = new RelativeDirectionTableCustom(numNext);

        AmuVector dv[100];
        AmuVector rdv[100];
        int       straight[100];
        assert(numNext <= 100);
        for (unsigned int i = 0; i < numNext; i++)
        {
            dv[i].setPoints(
                _inter->center(), _inter->next(i)->center());
            dv[i].setZ(0);
            dv[i].normalize();
            rdv[i].setPoints(
                _inter->next(i)->center(), _inter->center());
            rdv[i].setZ(0);
            rdv[i].normalize();
            straight[i] = -1;
        }
        for (unsigned int i = 0; i < numNext; i++)
        {
            double thetaMin = DBL_MAX;
            for (unsigned int j = 0; j < numNext; j++)
            {
                double theta = dv[i].calcAngle(rdv[j]);
                if (i == j)
                {
                    tmpRDTableCustom->setItem(i, j, RD::BACK);
                }
                else if (theta > 0)
                {
                    tmpRDTableCustom->setItem(i, j, RD::RIGHT);
                }
                else
                {
                    tmpRDTableCustom->setItem(i, j, RD::LEFT);
                }

                if (i != j && thetaMin > abs(theta))
                {
                    thetaMin    = abs(theta);
                    straight[i] = j;
                }
            }
        }
        for (unsigned int i = 0; i < numNext; i++)
        {
            int j = straight[i];
            if (j != -1 && static_cast<signed int>(i) == straight[j])
            {
                tmpRDTableCustom->setItem(i, j, RD::STRAIGHT);
                tmpRDTableCustom->setItem(j, i, RD::STRAIGHT);
            }
        }

        tmpRDTable = tmpRDTableCustom;
    }

    return tmpRDTable;
}

//======================================================================
RD_t IntersectionBuilder::_stoRD(const string& str)
{
    if (str.size() != 1)
    {
        return RD::NONE;
    }
    switch (std::tolower(static_cast<unsigned char>(str[0])))
    {
    case 's':
        return RD::STRAIGHT;
    case 't':
        return RD::BACK;
    case 'l':
        return RD::LEFT;
    case 'r':
        return RD::RIGHT;
    default:
        return RD::NONE;
    }
}
