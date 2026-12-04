#pragma once

#include <jade/b2d/JadeBox2D.hpp>

namespace Scion::Physics
{
class ContactListener;

/* Box2D 3 replaces velocity and position iterations with sub-steps. */
constexpr int DEFAULT_SUB_STEP_COUNT{ 4 };

/*
 * World
 * Owns the JadeBox2D world and polls its events after each step.
 * The solver runs on the calling thread (one worker) because the Lua pre-solve callback runs inside Step.
 */
class World
{
  public:
	explicit World( jade::b2d::Vec2 gravity );
	~World();

	World( const World& ) = delete;
	World& operator=( const World& ) = delete;
	World( World&& ) = delete;
	World& operator=( World&& ) = delete;

	[[nodiscard]] bool IsValid() const noexcept;
	[[nodiscard]] jade::b2d::WorldRef GetRef() const noexcept;

	/*
	 * @brief Steps the simulation, then hands the begin/end events to the contact listener.
	 * @param The time step in seconds.
	 */
	void Step( float timeStep );

	/* True while the solver runs. Queries, joints and explosions are not allowed then (pre-solve callbacks). */
	[[nodiscard]] bool IsStepping() const noexcept { return m_bStepping; }

	void SetSubStepCount( int subStepCount ) noexcept { m_SubStepCount = subStepCount < 1 ? 1 : subStepCount; }
	[[nodiscard]] int GetSubStepCount() const noexcept { return m_SubStepCount; }

	/*
	 * @brief Sets the listener that receives contact events and pre-solve calls. Pass nullptr to remove it.
	 * The listener is not owned and must outlive the world or be removed first.
	 */
	void SetContactListener( ContactListener* pListener );
	[[nodiscard]] ContactListener* GetContactListener() const noexcept { return m_pContactListener; }

	/*
	 * @brief Releases every contact the body is part of. Call before the body is destroyed.
	 */
	void DetachBody( jade::b2d::BodyRef body );

	/*
	 * @brief Takes a body that must not be destroyed while the solver runs, and destroys it after the step.
	 * A Lua garbage collection inside a pre-solve callback can release the last owner of a body.
	 */
	void DeferDestroy( std::unique_ptr<jade::b2d::Body> pBody );

  private:
	jade::b2d::World m_World;
	ContactListener* m_pContactListener{ nullptr };
	int m_SubStepCount{ DEFAULT_SUB_STEP_COUNT };
	bool m_bStepping{ false };
	std::vector<std::unique_ptr<jade::b2d::Body>> m_Deferred;
};

/*
 * @brief Finds the Scion world that owns the body.
 * @return Returns nullptr if the body or its world is no longer valid.
 */
[[nodiscard]] World* GetWorldFromBody( jade::b2d::BodyRef body );

} // namespace Scion::Physics
