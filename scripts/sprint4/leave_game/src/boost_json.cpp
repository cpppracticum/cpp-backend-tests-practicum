#include <boost/json/src.hpp>

#ifdef _MSC_VER
#include <cstddef>

extern "C" size_t __cdecl __std_find_first_not_of_trivial_pos_1(
    const void* _First, const void* _Last, unsigned char _Val) noexcept {
    const auto* p = static_cast<const unsigned char*>(_First);
    const auto* end = static_cast<const unsigned char*>(_Last);
    for (size_t i = 0; p + i < end; ++i) {
        if (p[i] != _Val) {
            return i;
        }
    }
    return static_cast<size_t>(end - p);
}
#endif
