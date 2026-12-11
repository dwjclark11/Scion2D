#pragma once
#include <entt/entt.hpp>
#include <sol/sol.hpp>
#include <type_traits>
#include <utility>
#include "Core/ECS/TypeHash.h"

namespace Scion::Core::ECS
{

enum ERegistryType
{
	LuaRegistry,
	ScionRegistry
};

class Registry
{
  public:
	Registry() = default;
	~Registry();

	Registry( Registry&& ) = default;
	Registry& operator=( Registry&& ) = default;
	// no copy
	Registry( const Registry& ) = delete;
	Registry& operator=( const Registry& ) = delete;

	/*
	 * @brief Checks to see if the entity is valid.
	 * @param the entity to check.
	 * @return Returns true if the entity is valid, false otherwise.
	 */
	inline bool IsValid( entt::entity entity ) const { return m_Registry.valid( entity ); }

	/*
	 * @brief Get the actual registry
	 * @return Returns the underlying entt::registry
	 */
	inline entt::registry& GetRegistry() { return m_Registry; }

	/*
	 * @brief Creates a new entity and adds it to the registry.
	 * @return Returns the newly created entt::entity.
	 */
	inline entt::entity CreateEntity() { return m_Registry.create(); }

	void ClearRegistry();
	void AddToPendingDestruction( entt::entity entity );
	void ClearPendingEntities();

	/*
	 * @brief The context is a general purpose map that can hold any type of variable.
	 * The variable must be movable and constructable.
	 * @tparam The template parameter is the type of variable that you want to hold in the map.
	 * This can be any type. EX: std::shared_ptr<YourType>.
	 * @return Returns a reference to the newly added context.
	 */
	template <typename TContext>
	std::remove_cvref_t<TContext>& AddToContext( TContext&& context );

	/*
	 * @brief Checks the map for the desired context variable and returns
	 * that if it exists in the map.
	 * @return Returns the desired context as a reference.
	 * @throw This will throw an exception if the given context does not exist
	 * or is not available.
	 */
	template <typename TContext>
	TContext& GetContext();

	template <typename TContext>
	TContext* TryGetContext();

	template <typename TContext>
	bool RemoveContext();

	template <typename TContext>
	bool HasContext();

	template <typename... Excludes>
	void DestroyEntities();

	static void CreateLuaRegistryBind( sol::state& lua, Registry& registry );

	template <typename TComponent>
	static void RegisterMetaComponent();

  private:
	entt::registry m_Registry;
	ERegistryType m_eType{ ERegistryType::ScionRegistry };
	std::vector<entt::entity> m_EntitiesPendingDestruction;
};

template <typename TComponent>
entt::runtime_view& add_component_to_view( Registry* registry, entt::runtime_view& view );

template <typename TComponent>
auto exclude_component_from_view( Registry* registry, entt::runtime_view* view );

} // namespace Scion::Core::ECS

#include "Registry.inl"
