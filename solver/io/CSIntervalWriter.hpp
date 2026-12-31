#pragma once

class RoadMap;

// 充電施設ごとのステップ実績 / One row per station and completed time step.
namespace CSIntervalWriter
{
    void prepareFile();
    void writeStep(const RoadMap& map);
}
