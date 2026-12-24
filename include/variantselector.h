#pragma once

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>

using namespace std;

namespace AssessmentVariantSelection {

inline std::size_t nextVariantIndex(const std::vector<int> &assignmentCounts)
{
    if (assignmentCounts.empty()) {
        return assignmentCounts.size();
    }
    return static_cast<std::size_t>(
        std::distance(assignmentCounts.begin(),
                      std::min_element(assignmentCounts.begin(), assignmentCounts.end())));
}

}
