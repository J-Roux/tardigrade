#pragma once


 #include <stddef.h>
namespace tartigrada { using size_t = ::size_t; }


namespace tartigrada
{

// Default no-op critical section for host builds.
// Pass your platform type to environment_t instead:
//
//   struct avr_cs_t {
//       unsigned char sreg_;
//       avr_cs_t()  noexcept : sreg_{SREG} { cli(); }
//       ~avr_cs_t() noexcept { SREG = sreg_; }
//   };
//   environment_t env{ critical_section<avr_cs_t> };
struct empty_critical_section_t
{
    empty_critical_section_t()  noexcept = default;
    ~empty_critical_section_t() noexcept = default;
};

// Tag that selects the critical section type in the environment_t constructor.
template<class CS>
struct critical_section_tag_t
{
    explicit constexpr critical_section_tag_t() noexcept = default;
};

template<class CS>
inline constexpr critical_section_tag_t<CS> critical_section{};

} // namespace tartigrada
