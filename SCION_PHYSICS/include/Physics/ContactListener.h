#pragma once
#include "UserData.h"
#include <jade/b2d/JadeBox2D.hpp>
#include <vector>

namespace Scion::Physics
{
class World;

/*
 * ContactListener
 * Box2D 3 reports contacts as events that are polled after the step, so this class is driven by the World
 * instead of being registered with it. It keeps the ObjectData contact sets and the last begin contact pair.
 * Touching shapes and sensor overlaps both count as contacts.
 */
class ContactListener
{
  public:
	ContactListener() = default;
	~ContactListener();

	ContactListener( const ContactListener& ) = delete;
	ContactListener& operator=( const ContactListener& ) = delete;

	/*
	 * @brief Reads the begin and end events of the last step. End events are handled first, so a begin
	 * in the same step is the pair that GetUserDataA and GetUserDataB return afterwards.
	 */
	void ProcessEvents( jade::b2d::WorldRef world );

	/*
	 * @brief Called by the world for touching shapes that have pre-solve events enabled. This runs inside Step.
	 * Calls the Lua onPreSolve functions. Returning false from Lua disables the contact for this step.
	 * @brief Note: friction and restitution overrides are not supported in Box2D 3 and are ignored.
	 */
	void PreSolve( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB, jade::b2d::Manifold& manifold );

	/*
	 * @brief Ends every contact the body is part of. Must be called before the body's user data is destroyed.
	 */
	void DetachBody( jade::b2d::BodyRef body );

	/*
	 * @brief Box2D 3 has no PostSolve callback. Shapes registered here get their Lua onPostSolve function
	 * called after each step, for every touching contact on an awake body, with the impulses of that step.
	 */
	void WatchPostSolve( jade::b2d::ShapeRef shape );

	UserData* GetUserDataA() { return m_pUserDataA; }
	UserData* GetUserDataB() { return m_pUserDataB; }

  private:
	friend class World;

	struct ActivePair
	{
		jade::b2d::ShapeId shapeIdA{};
		jade::b2d::ShapeId shapeIdB{};
		jade::b2d::BodyId bodyIdA{};
		jade::b2d::BodyId bodyIdB{};
		UserData* pUserDataA{ nullptr };
		UserData* pUserDataB{ nullptr };
	};

	void BeginContact( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB );
	void EndContact( jade::b2d::ShapeId shapeIdA, jade::b2d::ShapeId shapeIdB );
	void ReleasePair( const ActivePair& pair );
	void RunPostSolve();
	void RunHitEvents( jade::b2d::WorldRef world );
	void SetUserContacts( UserData* a, UserData* b );

  private:
	UserData* m_pUserDataA{ nullptr };
	UserData* m_pUserDataB{ nullptr };
	World* m_pWorld{ nullptr };
	std::vector<ActivePair> m_ActivePairs;
	std::vector<jade::b2d::ShapeId> m_PostSolveShapes;
};
} // namespace Scion::Physics
