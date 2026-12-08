#pragma once

#include <cstddef>
#include <vector>

#include "tuff/sample.h"

namespace tuff {

std::vector<size_t> detectOnsets(const Sample& sample, int sensitivity, int maxSlices);
std::vector<size_t> equalRegions(size_t frames, int count);
size_t snapToZeroCrossing(const Sample& sample, size_t frame, size_t radius);
void normalizeMarkers(std::vector<size_t>& markers, size_t frames, size_t minGap);

}
