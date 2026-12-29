#ifndef EMATES_FORK_NEIGHBORS_HPP
#define EMATES_FORK_NEIGHBORS_HPP

#include "Lane.hpp"
#include "ObjectInLane.hpp"
#include "Section.hpp"
#include <cmath>

// 分岐前後で走行帯が重なる間だけ隣の枝を考慮する。車間は車端間距離 [m]。
// Sibling lanes share a corridor until the body widths clear. Distances
// are bumper gaps [m] along the selected branch, also used before a shift.
struct ForkNeighbors
{
    const ObjectInLane* ahead  = nullptr;
    const ObjectInLane* behind = nullptr;
    double frontGap = 0;
    double rearGap  = 0;

    void observe(const ObjectInLane* car, const Lane* branch, double toFork,
                 bool checkBehind = false)
    {
        for (const auto* stem : branch->previousLanes())
        {
            if (stem->nextLanes().size() < 2
                || !dynamic_cast<const Section*>(branch->parent())) continue;
            for (const auto* other : stem->nextLanes())
            {
                if (other == branch || other->parent() != branch->parent()
                    || other->beginConnector() != branch->beginConnector()) continue;
                // 進入後、最後尾が自車より後ろなら、その先の車も見落とさない。
                // Once on the branch, the queue tail may already be behind us.
                consider(car, branch, toFork, other, other->frontAgent(-toFork), true);
                if (checkBehind && toFork < 0)
                    consider(car, branch, toFork, other, other->followingAgent(-toFork), false);
            }
        }
    }

private:
    void consider(const ObjectInLane* car, const Lane* branch, double toFork,
                  const Lane* other, const ObjectInLane* peer, bool forward)
    {
        if (!peer || peer == car) return;
        // 相手車体の向きに応じ、車長と車幅を自車経路の接線・法線へ投影。
        // Project the peer onto both axes of the local path, including yaw.
        const double x = std::min(branch->length(), peer->distance());
        const auto axis = branch->directionVector(x);
        const auto heading = peer->directionVector();
        const double norm = std::hypot(axis.x(), axis.y());
        const double otherNorm = std::hypot(heading.x(), heading.y());
        if (!(norm > 0 && otherNorm > 0)) return;
        const double u = axis.x() / norm, v = axis.y() / norm;
        const amu::math::AmuVector delta(branch->position(x), other->position(peer->distance()));
        const double c = std::abs(u * heading.x() + v * heading.y()) / otherNorm;
        const double s = std::abs(u * heading.y() - v * heading.x()) / otherNorm;
        const double lateral = std::abs(u * delta.y() - v * delta.x());
        if (2 * lateral >= car->bodyWidth() + c * peer->bodyWidth() + s * peer->bodyLength())
            return;
        const double centre = toFork + x + u * delta.x() + v * delta.y();
        const double gap = (forward ? centre : -centre)
            - (car->bodyLength() + c * peer->bodyLength() + s * peer->bodyWidth()) / 2;
        if (forward && (!ahead || gap < frontGap))
        {
            ahead = peer;
            frontGap = gap;
        }
        if (!forward && (!behind || gap < rearGap))
        {
            behind = peer;
            rearGap = gap;
        }
    }
};

#endif
