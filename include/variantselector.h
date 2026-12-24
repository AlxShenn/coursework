#pragma once

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <vector>

using namespace std;

namespace AssessmentVariantSelection {

inline size_t nextVariantIndex(const vector<int> &assignmentCounts)
{
    if (assignmentCounts.empty()) {
        return assignmentCounts.size();
    }
    return static_cast<size_t>(
        distance(assignmentCounts.begin(),
                      min_element(assignmentCounts.begin(), assignmentCounts.end())));
}

}
