#include "Core/Loaders/GameObjectFile.h"
#include "Core/ECS/Components/LightLimits.h"
#include "ScionUtilities/ByteIO.h"
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <unordered_map>
#include <zlib.h>

namespace fs = std::filesystem;

using Scion::Utilities::ByteReader;
using Scion::Utilities::ByteWriter;

namespace Scion::Core::Loaders
{
namespace
{
constexpr std::array<uint8_t, 4> MAGIC{ 'S', 'G', 'O', 'B' };

constexpr uint16_t FLAG_COMPRESSED{ 1u << 0 };
constexpr uint16_t KNOWN_FILE_FLAGS{ FLAG_COMPRESSED };

constexpr uint16_t COMP_ID{ 1u << 0 };
constexpr uint16_t COMP_TRANSFORM{ 1u << 1 };
constexpr uint16_t COMP_SPRITE{ 1u << 2 };
constexpr uint16_t COMP_BOX{ 1u << 3 };
constexpr uint16_t COMP_CIRCLE{ 1u << 4 };
constexpr uint16_t COMP_ANIMATION{ 1u << 5 };
constexpr uint16_t COMP_PHYSICS{ 1u << 6 };
constexpr uint16_t COMP_TEXT{ 1u << 7 };
constexpr uint16_t COMP_UI{ 1u << 8 };
constexpr uint16_t COMP_RELATIONSHIP{ 1u << 9 };
constexpr uint16_t COMP_LIGHT{ 1u << 10 };
constexpr uint16_t KNOWN_COMPONENTS_V1{ 0x03FF };
constexpr uint16_t KNOWN_COMPONENTS_V2{ 0x07FF };

constexpr uint8_t LIGHT_ENABLED{ 1u << 0 };
constexpr uint8_t LIGHT_CASTS_SHADOWS{ 1u << 1 };
constexpr uint8_t KNOWN_LIGHT_FLAGS{ LIGHT_ENABLED | LIGHT_CASTS_SHADOWS };

constexpr uint8_t TRANSFORM_HAS_LOCAL{ 1u << 0 };
constexpr uint8_t KNOWN_TRANSFORM_FLAGS{ TRANSFORM_HAS_LOCAL };

constexpr uint8_t SPRITE_HIDDEN{ 1u << 0 };
constexpr uint8_t SPRITE_ISO{ 1u << 1 };
constexpr uint8_t SPRITE_FLIP_X{ 1u << 2 };
constexpr uint8_t SPRITE_FLIP_Y{ 1u << 3 };
constexpr uint8_t KNOWN_SPRITE_FLAGS{ SPRITE_HIDDEN | SPRITE_ISO | SPRITE_FLIP_X | SPRITE_FLIP_Y };

constexpr uint8_t ANIM_VERTICAL{ 1u << 0 };
constexpr uint8_t ANIM_LOOPED{ 1u << 1 };
constexpr uint8_t KNOWN_ANIM_FLAGS{ ANIM_VERTICAL | ANIM_LOOPED };

constexpr uint8_t TEXT_HIDDEN{ 1u << 0 };
constexpr uint8_t KNOWN_TEXT_FLAGS{ TEXT_HIDDEN };

constexpr uint16_t PHYS_CIRCLE{ 1u << 0 };
constexpr uint16_t PHYS_BOX_SHAPE{ 1u << 1 };
constexpr uint16_t PHYS_FIXED_ROTATION{ 1u << 2 };
constexpr uint16_t PHYS_SENSOR{ 1u << 3 };
constexpr uint16_t PHYS_BULLET{ 1u << 4 };
constexpr uint16_t PHYS_USE_FILTERS{ 1u << 5 };
constexpr uint16_t PHYS_CAPSULE{ 1u << 6 };
constexpr uint16_t PHYS_CHAIN{ 1u << 7 };
constexpr uint16_t PHYS_CHAIN_LOOP{ 1u << 8 };
constexpr uint16_t PHYS_COLLIDER{ 1u << 9 };
constexpr uint16_t PHYS_TRIGGER{ 1u << 10 };
constexpr uint16_t PHYS_FRIENDLY{ 1u << 11 };
constexpr uint16_t KNOWN_PHYS_FLAGS{ 0x0FFF };

constexpr uint8_t MAX_BODY_TYPE{ 2 };

constexpr size_t HEADER_SIZE{ 16 };
constexpr size_t FOOTER_SIZE{ 4 };
constexpr size_t MIN_RECORD_SIZE{ 2 };
constexpr size_t MIN_STRING_SIZE{ 2 };
constexpr size_t MAX_FILE_SIZE{ 1024ull * 1024ull * 1024ull };
/* Deflate cannot expand more than about 1032 times, so a bigger claim is a lie. */
constexpr size_t MAX_INFLATE_RATIO{ 1100 };

bool SetError( GameObjectFileDiagnostics* pDiag, std::string sError )
{
	if ( pDiag )
		pDiag->sError = std::move( sError );

	return false;
}

bool AllFinite( std::initializer_list<float> values )
{
	for ( float f : values )
	{
		if ( !std::isfinite( f ) )
			return false;
	}

	return true;
}

std::string ObjectLabel( size_t index, const GameObjectRecord& record )
{
	std::string sLabel = "Object " + std::to_string( index );
	if ( record.id )
		sLabel += " [" + record.id->sName + "]";

	return sLabel;
}

/* True if following the link from every object never comes back to an object on the same walk. */
bool HasLoop( const std::vector<GameObjectRecord>& objects, uint32_t GameObjectRelationship::* pLink,
			  size_t& outBadIndex )
{
	/* 0 not seen, 1 on the current walk, 2 known to end. */
	std::vector<uint8_t> state( objects.size(), 0 );
	std::vector<uint32_t> walk;

	for ( size_t start = 0; start < objects.size(); ++start )
	{
		if ( state[ start ] != 0 )
			continue;

		walk.clear();
		uint32_t current = static_cast<uint32_t>( start );
		while ( current != GAME_OBJECT_NO_LINK && state[ current ] == 0 )
		{
			state[ current ] = 1;
			walk.push_back( current );
			const auto& rel = objects[ current ].relationship;
			current = rel ? ( *rel ).*pLink : GAME_OBJECT_NO_LINK;
		}

		if ( current != GAME_OBJECT_NO_LINK && state[ current ] == 1 )
		{
			outBadIndex = current;
			return true;
		}

		for ( uint32_t visited : walk )
			state[ visited ] = 2;
	}

	return false;
}

class StringTable
{
  public:
	uint32_t Intern( const std::string& s )
	{
		auto it = m_Lookup.find( s );
		if ( it != m_Lookup.end() )
			return it->second;

		const auto index = static_cast<uint32_t>( m_Strings.size() );
		m_Strings.push_back( s );
		m_Lookup.emplace( s, index );
		return index;
	}

	const std::vector<std::string>& Strings() const { return m_Strings; }

  private:
	std::vector<std::string> m_Strings{};
	std::unordered_map<std::string, uint32_t> m_Lookup{};
};

void WriteRecord( ByteWriter& w, const GameObjectRecord& r, StringTable& strings )
{
	uint16_t mask = 0;
	if ( r.id )
		mask |= COMP_ID;
	if ( r.transform )
		mask |= COMP_TRANSFORM;
	if ( r.sprite )
		mask |= COMP_SPRITE;
	if ( r.boxCollider )
		mask |= COMP_BOX;
	if ( r.circleCollider )
		mask |= COMP_CIRCLE;
	if ( r.animation )
		mask |= COMP_ANIMATION;
	if ( r.physics )
		mask |= COMP_PHYSICS;
	if ( r.text )
		mask |= COMP_TEXT;
	if ( r.bHasUI )
		mask |= COMP_UI;
	if ( r.relationship )
		mask |= COMP_RELATIONSHIP;
	if ( r.light )
		mask |= COMP_LIGHT;

	w.U16( mask );

	if ( r.id )
	{
		w.U32( strings.Intern( r.id->sName ) );
		w.U32( strings.Intern( r.id->sGroup ) );
	}

	if ( r.transform )
	{
		const auto& t = *r.transform;
		w.U8( t.bHasLocal ? TRANSFORM_HAS_LOCAL : 0 );
		w.F32( t.positionX );
		w.F32( t.positionY );
		w.F32( t.scaleX );
		w.F32( t.scaleY );
		w.F32( t.rotation );
		if ( t.bHasLocal )
		{
			w.F32( t.localPositionX );
			w.F32( t.localPositionY );
			w.F32( t.localRotation );
		}
	}

	if ( r.sprite )
	{
		const auto& s = *r.sprite;
		uint8_t flags = 0;
		if ( s.bHidden )
			flags |= SPRITE_HIDDEN;
		if ( s.bIsoMetric )
			flags |= SPRITE_ISO;
		if ( s.bFlipX )
			flags |= SPRITE_FLIP_X;
		if ( s.bFlipY )
			flags |= SPRITE_FLIP_Y;

		w.U8( flags );
		w.U32( strings.Intern( s.sTexture ) );
		w.F32( s.width );
		w.F32( s.height );
		w.I32( s.startX );
		w.I32( s.startY );
		w.I32( s.layer );
		w.U32( s.color );
		if ( s.bIsoMetric )
		{
			w.I32( s.isoCellX );
			w.I32( s.isoCellY );
		}
	}

	if ( r.boxCollider )
	{
		const auto& b = *r.boxCollider;
		w.I32( b.width );
		w.I32( b.height );
		w.F32( b.offsetX );
		w.F32( b.offsetY );
	}

	if ( r.circleCollider )
	{
		const auto& c = *r.circleCollider;
		w.F32( c.radius );
		w.F32( c.offsetX );
		w.F32( c.offsetY );
	}

	if ( r.animation )
	{
		const auto& a = *r.animation;
		w.U16( a.numFrames );
		w.U16( a.frameRate );
		w.U8( static_cast<uint8_t>( ( a.bVertical ? ANIM_VERTICAL : 0 ) | ( a.bLooped ? ANIM_LOOPED : 0 ) ) );
	}

	if ( r.physics )
	{
		const auto& p = *r.physics;
		uint16_t flags = 0;
		if ( p.bCircle )
			flags |= PHYS_CIRCLE;
		if ( p.bBoxShape )
			flags |= PHYS_BOX_SHAPE;
		if ( p.bFixedRotation )
			flags |= PHYS_FIXED_ROTATION;
		if ( p.bIsSensor )
			flags |= PHYS_SENSOR;
		if ( p.bIsBullet )
			flags |= PHYS_BULLET;
		if ( p.bUseFilters )
			flags |= PHYS_USE_FILTERS;
		if ( p.bCapsule )
			flags |= PHYS_CAPSULE;
		if ( p.bChain )
			flags |= PHYS_CHAIN;
		if ( p.bChainLoop )
			flags |= PHYS_CHAIN_LOOP;
		if ( p.bCollider )
			flags |= PHYS_COLLIDER;
		if ( p.bTrigger )
			flags |= PHYS_TRIGGER;
		if ( p.bIsFriendly )
			flags |= PHYS_FRIENDLY;

		w.U8( p.bodyType );
		w.U16( flags );
		w.F32( p.density );
		w.F32( p.friction );
		w.F32( p.restitution );
		w.F32( p.restitutionThreshold );
		w.F32( p.radius );
		w.F32( p.gravityScale );
		w.U16( p.filterCategory );
		w.U16( p.filterMask );
		w.U16( static_cast<uint16_t>( p.groupIndex ) );
		w.F32( p.capsuleHalfLength );
		w.F32( p.cornerRadius );
		w.F32( p.linearDamping );
		w.F32( p.angularDamping );
		w.F32( p.angle );
		w.U16( static_cast<uint16_t>( p.points.size() / 2 ) );
		for ( float f : p.points )
			w.F32( f );

		w.U32( strings.Intern( p.sTag ) );
		w.U32( strings.Intern( p.sObjectGroup ) );
	}

	if ( r.text )
	{
		const auto& t = *r.text;
		w.U32( strings.Intern( t.sText ) );
		w.U32( strings.Intern( t.sFontName ) );
		w.I32( t.padding );
		w.F32( t.wrap );
		w.U8( t.bHidden ? TEXT_HIDDEN : 0 );
		w.U32( t.color );
	}

	if ( r.relationship )
	{
		const auto& rel = *r.relationship;
		w.U32( rel.parent );
		w.U32( rel.nextSibling );
		w.U32( rel.prevSibling );
		w.U32( rel.firstChild );
	}

	if ( r.light )
	{
		const auto& l = *r.light;
		w.U8( l.type );
		w.F32( l.colorR );
		w.F32( l.colorG );
		w.F32( l.colorB );
		w.F32( l.intensity );
		w.F32( l.radius );
		w.F32( l.falloff );
		w.F32( l.offsetX );
		w.F32( l.offsetY );
		w.F32( l.height );
		w.F32( l.direction );
		w.F32( l.innerAngle );
		w.F32( l.outerAngle );
		w.U8( static_cast<uint8_t>( ( l.bEnabled ? LIGHT_ENABLED : 0 ) |
									( l.bCastsShadows ? LIGHT_CASTS_SHADOWS : 0 ) ) );
	}
}

bool ReadString( ByteReader& reader, const std::vector<std::string>& strings, std::string& out )
{
	const uint32_t index = reader.U32();
	if ( reader.Failed() || index >= strings.size() )
		return false;

	out = strings[ index ];
	return true;
}

/* Returns an empty string on success, otherwise the reason. */
std::string ReadRecord( ByteReader& reader, const std::vector<std::string>& strings, uint16_t version,
						GameObjectRecord& r )
{
	const uint16_t mask = reader.U16();
	if ( reader.Failed() )
		return "cut off";

	const uint16_t knownComponents = version >= 2 ? KNOWN_COMPONENTS_V2 : KNOWN_COMPONENTS_V1;
	if ( ( mask & ~knownComponents ) != 0 )
		return "unknown components";

	if ( mask & COMP_ID )
	{
		GameObjectId id;
		if ( !ReadString( reader, strings, id.sName ) || !ReadString( reader, strings, id.sGroup ) )
			return "bad id";

		r.id = std::move( id );
	}

	if ( mask & COMP_TRANSFORM )
	{
		GameObjectTransform t;
		const uint8_t flags = reader.U8();
		if ( ( flags & ~KNOWN_TRANSFORM_FLAGS ) != 0 )
			return "unknown transform flags";

		t.positionX = reader.F32();
		t.positionY = reader.F32();
		t.scaleX = reader.F32();
		t.scaleY = reader.F32();
		t.rotation = reader.F32();
		t.bHasLocal = ( flags & TRANSFORM_HAS_LOCAL ) != 0;
		if ( t.bHasLocal )
		{
			t.localPositionX = reader.F32();
			t.localPositionY = reader.F32();
			t.localRotation = reader.F32();
		}

		r.transform = t;
	}

	if ( mask & COMP_SPRITE )
	{
		GameObjectSprite s;
		const uint8_t flags = reader.U8();
		if ( ( flags & ~KNOWN_SPRITE_FLAGS ) != 0 )
			return "unknown sprite flags";

		if ( !ReadString( reader, strings, s.sTexture ) )
			return "bad sprite texture";

		s.width = reader.F32();
		s.height = reader.F32();
		s.startX = reader.I32();
		s.startY = reader.I32();
		s.layer = reader.I32();
		s.color = reader.U32();
		s.bHidden = ( flags & SPRITE_HIDDEN ) != 0;
		s.bIsoMetric = ( flags & SPRITE_ISO ) != 0;
		s.bFlipX = ( flags & SPRITE_FLIP_X ) != 0;
		s.bFlipY = ( flags & SPRITE_FLIP_Y ) != 0;
		if ( s.bIsoMetric )
		{
			s.isoCellX = reader.I32();
			s.isoCellY = reader.I32();
		}

		r.sprite = std::move( s );
	}

	if ( mask & COMP_BOX )
	{
		GameObjectBoxCollider b;
		b.width = reader.I32();
		b.height = reader.I32();
		b.offsetX = reader.F32();
		b.offsetY = reader.F32();
		r.boxCollider = b;
	}

	if ( mask & COMP_CIRCLE )
	{
		GameObjectCircleCollider c;
		c.radius = reader.F32();
		c.offsetX = reader.F32();
		c.offsetY = reader.F32();
		r.circleCollider = c;
	}

	if ( mask & COMP_ANIMATION )
	{
		GameObjectAnimation a;
		a.numFrames = reader.U16();
		a.frameRate = reader.U16();
		const uint8_t flags = reader.U8();
		if ( ( flags & ~KNOWN_ANIM_FLAGS ) != 0 )
			return "unknown animation flags";

		a.bVertical = ( flags & ANIM_VERTICAL ) != 0;
		a.bLooped = ( flags & ANIM_LOOPED ) != 0;
		r.animation = a;
	}

	if ( mask & COMP_PHYSICS )
	{
		GameObjectPhysics p;
		p.bodyType = reader.U8();
		const uint16_t flags = reader.U16();
		if ( p.bodyType > MAX_BODY_TYPE )
			return "bad physics body type";

		if ( ( flags & ~KNOWN_PHYS_FLAGS ) != 0 )
			return "unknown physics flags";

		p.density = reader.F32();
		p.friction = reader.F32();
		p.restitution = reader.F32();
		p.restitutionThreshold = reader.F32();
		p.radius = reader.F32();
		p.gravityScale = reader.F32();
		p.filterCategory = reader.U16();
		p.filterMask = reader.U16();
		p.groupIndex = static_cast<int16_t>( reader.U16() );
		p.capsuleHalfLength = reader.F32();
		p.cornerRadius = reader.F32();
		p.linearDamping = reader.F32();
		p.angularDamping = reader.F32();
		p.angle = reader.F32();
		const uint16_t pointCount = reader.U16();
		if ( reader.Failed() )
			return "cut off";

		if ( pointCount > GameObjectFile::MAX_POINTS || static_cast<size_t>( pointCount ) * 8 > reader.Remaining() )
			return "bad physics point count";

		p.points.resize( static_cast<size_t>( pointCount ) * 2 );
		for ( float& f : p.points )
			f = reader.F32();

		if ( !ReadString( reader, strings, p.sTag ) || !ReadString( reader, strings, p.sObjectGroup ) )
			return "bad physics tag";

		p.bCircle = ( flags & PHYS_CIRCLE ) != 0;
		p.bBoxShape = ( flags & PHYS_BOX_SHAPE ) != 0;
		p.bFixedRotation = ( flags & PHYS_FIXED_ROTATION ) != 0;
		p.bIsSensor = ( flags & PHYS_SENSOR ) != 0;
		p.bIsBullet = ( flags & PHYS_BULLET ) != 0;
		p.bUseFilters = ( flags & PHYS_USE_FILTERS ) != 0;
		p.bCapsule = ( flags & PHYS_CAPSULE ) != 0;
		p.bChain = ( flags & PHYS_CHAIN ) != 0;
		p.bChainLoop = ( flags & PHYS_CHAIN_LOOP ) != 0;
		p.bCollider = ( flags & PHYS_COLLIDER ) != 0;
		p.bTrigger = ( flags & PHYS_TRIGGER ) != 0;
		p.bIsFriendly = ( flags & PHYS_FRIENDLY ) != 0;
		r.physics = std::move( p );
	}

	if ( mask & COMP_TEXT )
	{
		GameObjectText t;
		if ( !ReadString( reader, strings, t.sText ) || !ReadString( reader, strings, t.sFontName ) )
			return "bad text";

		t.padding = reader.I32();
		t.wrap = reader.F32();
		const uint8_t flags = reader.U8();
		if ( ( flags & ~KNOWN_TEXT_FLAGS ) != 0 )
			return "unknown text flags";

		t.bHidden = ( flags & TEXT_HIDDEN ) != 0;
		t.color = reader.U32();
		r.text = std::move( t );
	}

	r.bHasUI = ( mask & COMP_UI ) != 0;

	if ( mask & COMP_RELATIONSHIP )
	{
		GameObjectRelationship rel;
		rel.parent = reader.U32();
		rel.nextSibling = reader.U32();
		rel.prevSibling = reader.U32();
		rel.firstChild = reader.U32();
		r.relationship = rel;
	}

	if ( mask & COMP_LIGHT )
	{
		GameObjectLight l;
		l.type = reader.U8();
		l.colorR = reader.F32();
		l.colorG = reader.F32();
		l.colorB = reader.F32();
		l.intensity = reader.F32();
		l.radius = reader.F32();
		l.falloff = reader.F32();
		l.offsetX = reader.F32();
		l.offsetY = reader.F32();
		l.height = reader.F32();
		l.direction = reader.F32();
		l.innerAngle = reader.F32();
		l.outerAngle = reader.F32();
		const uint8_t flags = reader.U8();
		if ( reader.Failed() )
			return "cut off";

		if ( ( flags & ~KNOWN_LIGHT_FLAGS ) != 0 )
			return "unknown light flags";

		l.bEnabled = ( flags & LIGHT_ENABLED ) != 0;
		l.bCastsShadows = ( flags & LIGHT_CASTS_SHADOWS ) != 0;
		r.light = l;
	}

	if ( reader.Failed() )
		return "cut off";

	return {};
}

} // namespace

bool GameObjectFile::Validate( const GameObjectData& data, GameObjectFileDiagnostics* pDiag )
{
	const auto& objects = data.objects;
	if ( objects.size() >= GAME_OBJECT_NO_LINK )
		return SetError( pDiag, "Too many game objects" );

	for ( size_t i = 0; i < objects.size(); ++i )
	{
		const auto& o = objects[ i ];
		const auto bad = [ & ]( const char* pWhat ) { return SetError( pDiag, ObjectLabel( i, o ) + ": " + pWhat ); };

		if ( o.id && ( o.id->sName.size() > 0xFFFF || o.id->sGroup.size() > 0xFFFF ) )
			return bad( "name or group is too long" );

		if ( o.transform )
		{
			const auto& t = *o.transform;
			if ( !AllFinite( { t.positionX,
							   t.positionY,
							   t.scaleX,
							   t.scaleY,
							   t.rotation,
							   t.localPositionX,
							   t.localPositionY,
							   t.localRotation } ) )
				return bad( "transform is not a finite number" );
		}

		if ( o.sprite )
		{
			const auto& s = *o.sprite;
			if ( !AllFinite( { s.width, s.height } ) )
				return bad( "sprite size is not a finite number" );

			if ( s.sTexture.size() > 0xFFFF )
				return bad( "texture name is too long" );
		}

		if ( o.boxCollider && !AllFinite( { o.boxCollider->offsetX, o.boxCollider->offsetY } ) )
			return bad( "box collider is not a finite number" );

		if ( o.circleCollider &&
			 !AllFinite( { o.circleCollider->radius, o.circleCollider->offsetX, o.circleCollider->offsetY } ) )
			return bad( "circle collider is not a finite number" );

		if ( o.physics )
		{
			const auto& p = *o.physics;
			if ( p.bodyType > MAX_BODY_TYPE )
				return bad( "bad physics body type" );

			if ( !AllFinite( { p.density,
							   p.friction,
							   p.restitution,
							   p.restitutionThreshold,
							   p.radius,
							   p.gravityScale,
							   p.capsuleHalfLength,
							   p.cornerRadius,
							   p.linearDamping,
							   p.angularDamping,
							   p.angle } ) )
				return bad( "physics is not a finite number" );

			if ( p.points.size() % 2 != 0 || p.points.size() > MAX_POINTS * 2 )
				return bad( "bad physics point count" );

			for ( float f : p.points )
			{
				if ( !std::isfinite( f ) )
					return bad( "physics point is not a finite number" );
			}

			if ( p.sTag.size() > 0xFFFF || p.sObjectGroup.size() > 0xFFFF )
				return bad( "physics tag or group is too long" );
		}

		if ( o.text )
		{
			if ( !std::isfinite( o.text->wrap ) )
				return bad( "text wrap is not a finite number" );

			if ( o.text->sText.size() > 0xFFFF || o.text->sFontName.size() > 0xFFFF )
				return bad( "text or font name is too long" );
		}

		if ( o.light )
		{
			using namespace Scion::Core::ECS::LightLimits;
			const auto& l = *o.light;
			if ( l.type >= Scion::Core::ECS::LIGHT_TYPE_COUNT )
				return bad( "bad light type" );

			if ( !InRange( l.colorR, MIN_COLOR, MAX_COLOR ) || !InRange( l.colorG, MIN_COLOR, MAX_COLOR ) ||
				 !InRange( l.colorB, MIN_COLOR, MAX_COLOR ) )
				return bad( "light color is out of range" );

			if ( !InRange( l.intensity, MIN_INTENSITY, MAX_INTENSITY ) )
				return bad( "light intensity is out of range" );

			if ( !InRange( l.radius, MIN_RADIUS, MAX_RADIUS ) )
				return bad( "light radius is out of range" );

			if ( !InRange( l.falloff, MIN_FALLOFF, MAX_FALLOFF ) )
				return bad( "light falloff is out of range" );

			if ( !std::isfinite( l.offsetX ) || !std::isfinite( l.offsetY ) || !std::isfinite( l.direction ) )
				return bad( "light offset or direction is not a finite number" );

			if ( !InRange( l.height, MIN_HEIGHT, MAX_HEIGHT ) )
				return bad( "light height is out of range" );

			if ( !InRange( l.innerAngle, MIN_ANGLE, MAX_ANGLE ) || !InRange( l.outerAngle, MIN_ANGLE, MAX_ANGLE ) ||
				 l.innerAngle > l.outerAngle )
				return bad( "light angles are out of range" );
		}

		if ( o.relationship )
		{
			const auto& rel = *o.relationship;
			for ( uint32_t link : { rel.parent, rel.nextSibling, rel.prevSibling, rel.firstChild } )
			{
				if ( link != GAME_OBJECT_NO_LINK && link >= objects.size() )
					return bad( "relationship points to an object that does not exist" );
			}
		}
	}

	size_t badIndex = 0;
	if ( HasLoop( objects, &GameObjectRelationship::parent, badIndex ) )
		return SetError( pDiag, ObjectLabel( badIndex, objects[ badIndex ] ) + ": parent links form a loop" );

	if ( HasLoop( objects, &GameObjectRelationship::nextSibling, badIndex ) )
		return SetError( pDiag, ObjectLabel( badIndex, objects[ badIndex ] ) + ": sibling links form a loop" );

	return true;
}

bool GameObjectFile::Serialize( const GameObjectData& data, std::vector<uint8_t>& outBytes,
								GameObjectFileDiagnostics* pDiag )
{
	if ( !Validate( data, pDiag ) )
		return false;

	StringTable strings;
	std::vector<uint8_t> objectBytes;
	{
		ByteWriter objectWriter{ objectBytes };
		for ( const auto& record : data.objects )
			WriteRecord( objectWriter, record, strings );
	}

	std::vector<uint8_t> payload;
	{
		ByteWriter payloadWriter{ payload };
		for ( const auto& s : strings.Strings() )
			payloadWriter.String16( s );

		payloadWriter.Bytes( objectBytes.data(), objectBytes.size() );
	}

	if ( payload.size() > MAX_FILE_SIZE )
		return SetError( pDiag, "Game objects are too large to write" );

	outBytes.clear();
	ByteWriter writer{ outBytes };
	writer.Bytes( MAGIC.data(), MAGIC.size() );
	writer.U16( FORMAT_VERSION );
	writer.U16( data.bCompressed ? FLAG_COMPRESSED : 0 );
	writer.U32( static_cast<uint32_t>( data.objects.size() ) );
	writer.U32( static_cast<uint32_t>( strings.Strings().size() ) );

	if ( data.bCompressed )
	{
		uLongf compressedSize = compressBound( static_cast<uLong>( payload.size() ) );
		std::vector<uint8_t> compressed( compressedSize );
		const int result = compress2( compressed.data(),
									  &compressedSize,
									  payload.data(),
									  static_cast<uLong>( payload.size() ),
									  Z_DEFAULT_COMPRESSION );
		if ( result != Z_OK )
			return SetError( pDiag, "Failed to compress the game objects" );

		writer.U32( static_cast<uint32_t>( payload.size() ) );
		writer.Bytes( compressed.data(), compressedSize );
	}
	else
	{
		writer.Bytes( payload.data(), payload.size() );
	}

	if ( outBytes.size() > MAX_FILE_SIZE )
		return SetError( pDiag, "Game objects are too large to write" );

	const uint32_t crc = static_cast<uint32_t>( crc32( 0L, outBytes.data(), static_cast<uInt>( outBytes.size() ) ) );
	writer.U32( crc );
	return true;
}

std::optional<GameObjectData> GameObjectFile::Deserialize( const uint8_t* pBytes, size_t size,
														   GameObjectFileDiagnostics* pDiag )
{
	if ( size == 0 )
		return GameObjectData{};

	if ( !pBytes )
	{
		SetError( pDiag, "No data to read" );
		return std::nullopt;
	}

	if ( size > MAX_FILE_SIZE )
	{
		SetError( pDiag, "File is too large" );
		return std::nullopt;
	}

	if ( size < HEADER_SIZE + FOOTER_SIZE )
	{
		SetError( pDiag, "File is too small to be a game object file" );
		return std::nullopt;
	}

	if ( std::memcmp( pBytes, MAGIC.data(), MAGIC.size() ) != 0 )
	{
		SetError( pDiag, "Not a game object file (bad magic)" );
		return std::nullopt;
	}

	const size_t bodySize = size - FOOTER_SIZE;
	ByteReader header{ pBytes, bodySize };
	header.Take( MAGIC.size() );

	const uint16_t version = header.U16();
	if ( version < OLDEST_READABLE_VERSION || version > FORMAT_VERSION )
	{
		SetError( pDiag,
				  "Unsupported game object version " + std::to_string( version ) + ", expected " +
					  std::to_string( OLDEST_READABLE_VERSION ) + " to " + std::to_string( FORMAT_VERSION ) );
		return std::nullopt;
	}

	{
		ByteReader footer{ pBytes + bodySize, FOOTER_SIZE };
		const uint32_t storedCrc = footer.U32();
		const uint32_t actualCrc = static_cast<uint32_t>( crc32( 0L, pBytes, static_cast<uInt>( bodySize ) ) );
		if ( storedCrc != actualCrc )
		{
			SetError( pDiag, "Game object checksum does not match, the file is corrupt" );
			return std::nullopt;
		}
	}

	const uint16_t flags = header.U16();
	if ( ( flags & ~KNOWN_FILE_FLAGS ) != 0 )
	{
		SetError( pDiag, "Game object file has unknown flags" );
		return std::nullopt;
	}

	GameObjectData data;
	data.bCompressed = ( flags & FLAG_COMPRESSED ) != 0;
	const uint32_t objectCount = header.U32();
	const uint32_t stringCount = header.U32();

	std::vector<uint8_t> inflated;
	const uint8_t* pPayload = pBytes + HEADER_SIZE;
	size_t payloadSize = bodySize - HEADER_SIZE;

	if ( data.bCompressed )
	{
		if ( payloadSize < 4 )
		{
			SetError( pDiag, "Game object file is cut off" );
			return std::nullopt;
		}

		ByteReader sizeReader{ pPayload, payloadSize };
		const uint32_t rawSize = sizeReader.U32();
		const size_t compressedSize = payloadSize - 4;
		if ( rawSize > MAX_FILE_SIZE || rawSize > ( compressedSize + 1 ) * MAX_INFLATE_RATIO )
		{
			SetError( pDiag, "Game object file has a bad payload size" );
			return std::nullopt;
		}

		inflated.resize( static_cast<size_t>( rawSize ) + 1 );
		uLongf destSize = rawSize;
		const int result = uncompress( inflated.data(), &destSize, pPayload + 4, static_cast<uLong>( compressedSize ) );
		if ( result != Z_OK || destSize != rawSize )
		{
			SetError( pDiag, "Failed to decompress the game objects" );
			return std::nullopt;
		}

		pPayload = inflated.data();
		payloadSize = rawSize;
	}

	if ( static_cast<uint64_t>( stringCount ) * MIN_STRING_SIZE > payloadSize ||
		 static_cast<uint64_t>( objectCount ) * MIN_RECORD_SIZE > payloadSize )
	{
		SetError( pDiag, "Game object counts do not fit in the file" );
		return std::nullopt;
	}

	ByteReader reader{ pPayload, payloadSize };

	std::vector<std::string> strings( stringCount );
	for ( auto& s : strings )
	{
		if ( !reader.String16( s ) )
		{
			SetError( pDiag, "Game object string table is cut off" );
			return std::nullopt;
		}
	}

	data.objects.resize( objectCount );
	for ( uint32_t i = 0; i < objectCount; ++i )
	{
		const std::string sReason = ReadRecord( reader, strings, version, data.objects[ i ] );
		if ( !sReason.empty() )
		{
			SetError( pDiag, "Object " + std::to_string( i ) + ": " + sReason );
			return std::nullopt;
		}
	}

	if ( reader.Remaining() != 0 )
	{
		SetError( pDiag, "Game object file has extra data after the last object" );
		return std::nullopt;
	}

	if ( !Validate( data, pDiag ) )
		return std::nullopt;

	return data;
}

bool GameObjectFile::Write( const GameObjectData& data, const fs::path& path, GameObjectFileDiagnostics* pDiag )
{
	std::vector<uint8_t> bytes;
	if ( !Serialize( data, bytes, pDiag ) )
		return false;

	fs::path tempPath = path;
	tempPath += ".tmp";

	{
		std::ofstream file{ tempPath, std::ios::binary | std::ios::trunc };
		if ( !file.is_open() )
			return SetError( pDiag, "Failed to open [" + tempPath.string() + "] for writing" );

		file.write( reinterpret_cast<const char*>( bytes.data() ), static_cast<std::streamsize>( bytes.size() ) );
		file.flush();
		if ( !file.good() )
		{
			file.close();
			std::error_code ec;
			fs::remove( tempPath, ec );
			return SetError( pDiag, "Failed to write [" + tempPath.string() + "]" );
		}
	}

	std::error_code ec;
	fs::rename( tempPath, path, ec );
	if ( ec )
	{
		std::error_code removeEc;
		fs::remove( tempPath, removeEc );
		return SetError( pDiag, "Failed to replace [" + path.string() + "]: " + ec.message() );
	}

	return true;
}

std::optional<GameObjectData> GameObjectFile::Read( const fs::path& path, GameObjectFileDiagnostics* pDiag )
{
	std::error_code ec;
	const auto fileSize = fs::file_size( path, ec );
	if ( ec )
	{
		SetError( pDiag, "Failed to get the size of [" + path.string() + "]: " + ec.message() );
		return std::nullopt;
	}

	if ( fileSize == 0 )
		return GameObjectData{};

	if ( fileSize > MAX_FILE_SIZE )
	{
		SetError( pDiag, "File [" + path.string() + "] is too large" );
		return std::nullopt;
	}

	std::ifstream file{ path, std::ios::binary };
	if ( !file.is_open() )
	{
		SetError( pDiag, "Failed to open [" + path.string() + "]" );
		return std::nullopt;
	}

	std::vector<uint8_t> bytes( static_cast<size_t>( fileSize ) );
	file.read( reinterpret_cast<char*>( bytes.data() ), static_cast<std::streamsize>( bytes.size() ) );
	if ( static_cast<size_t>( file.gcount() ) != bytes.size() )
	{
		SetError( pDiag, "Failed to read [" + path.string() + "]" );
		return std::nullopt;
	}

	return Deserialize( bytes.data(), bytes.size(), pDiag );
}

} // namespace Scion::Core::Loaders
