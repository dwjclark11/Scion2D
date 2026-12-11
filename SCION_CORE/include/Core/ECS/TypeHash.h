#pragma once
#include <entt/entt.hpp>
#include <memory>

// GCC prints unique_ptr<X> differently when deduced (make_unique) than when typed by hand, so
// EnTT's name-based type_hash differed between AddToContext and GetContext in optimized builds.
// Hash unique_ptr from T and D instead of the printed name.
template <typename T, typename D>
struct entt::type_hash<std::unique_ptr<T, D>>
{
	[[nodiscard]] static constexpr entt::id_type value() noexcept
	{
		return ( entt::type_hash<T>::value() * 16777619u ) ^ entt::type_hash<D>::value() ^ 0x75697074u;
	}

	[[nodiscard]] constexpr operator entt::id_type() const noexcept { return value(); }
};
