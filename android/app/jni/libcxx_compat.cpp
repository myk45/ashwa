// NDK r26 (libc++ 17) exposes <format> but its prebuilt libc++_shared.so lacks the
// out-of-line key function of std::format_error. Supplying it here emits the vtable
// and typeinfo. Remove when moving to an NDK whose libc++ ships them (r27+).
#include <format>

#if defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 180000
namespace std {
inline namespace __ndk1 {
format_error::~format_error() noexcept = default;
}  // namespace __ndk1
}  // namespace std
#endif
