#include "Physics/Box2DWrappers.h"
#include "Physics/UserData.h"

namespace Scion::Physics
{
void BodyDestroyer::operator()( jade::b2d::Body* pBody ) const
{
	if ( !pBody )
		return;

	// Contacts must be released while the user data is still alive
	if ( auto* pWorld = GetWorldFromBody( *pBody ) )
	{
		pWorld->DetachBody( *pBody );

		if ( pWorld->IsStepping() )
		{
			// The user data is released with the owner, but the body lives until the step ends
			for ( const auto& shape : pBody->GetShapes() )
				shape.SetUserData<UserData>( nullptr );

			pWorld->DeferDestroy( std::unique_ptr<jade::b2d::Body>{ pBody } );
			return;
		}
	}

	delete pBody;
}
} // namespace Scion::Physics
