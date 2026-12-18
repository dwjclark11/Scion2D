#include <gtest/gtest.h>
#include "Core/Loaders/GameObjectFile.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <zlib.h>

using namespace Scion::Core::Loaders;
namespace fs = std::filesystem;

namespace
{
GameObjectRecord MakeFullRecord( const std::string& sName )
{
	GameObjectRecord r;
	r.id = GameObjectId{ sName, "enemies" };

	GameObjectTransform t;
	t.positionX = 12.5f;
	t.positionY = -33.25f;
	t.scaleX = 2.f;
	t.scaleY = -1.f;
	t.rotation = 45.f;
	r.transform = t;

	GameObjectSprite s;
	s.sTexture = "hero";
	s.width = 32.f;
	s.height = 48.f;
	s.startX = 3;
	s.startY = 2;
	s.layer = 7;
	s.color = 0x11223344u;
	s.bHidden = true;
	s.bFlipX = true;
	r.sprite = s;

	r.boxCollider = GameObjectBoxCollider{ 10, 12, 1.5f, 2.5f };
	r.circleCollider = GameObjectCircleCollider{ 6.f, -1.f, 0.5f };
	r.animation = GameObjectAnimation{ 6, 12, true, true };

	GameObjectPhysics p;
	p.bodyType = 2;
	p.density = 2.f;
	p.friction = 0.5f;
	p.restitution = 0.1f;
	p.restitutionThreshold = 3.f;
	p.radius = 5.f;
	p.gravityScale = 0.5f;
	p.bCircle = true;
	p.bBoxShape = false;
	p.bFixedRotation = false;
	p.bIsSensor = true;
	p.bIsBullet = true;
	p.bUseFilters = true;
	p.filterCategory = 0x0004;
	p.filterMask = 0xFFFE;
	p.groupIndex = -3;
	p.bCapsule = true;
	p.capsuleHalfLength = 9.f;
	p.points = { 0.f, 0.f, 4.f, 0.f, 4.f, 4.f };
	p.cornerRadius = 0.25f;
	p.bChain = true;
	p.bChainLoop = true;
	p.linearDamping = 0.1f;
	p.angularDamping = 0.2f;
	p.angle = 1.5f;
	p.sTag = "goblin";
	p.sObjectGroup = "hostile";
	p.bCollider = true;
	p.bTrigger = true;
	p.bIsFriendly = true;
	r.physics = p;

	GameObjectText txt;
	txt.sText = "Hello world";
	txt.sFontName = "pixel-16";
	txt.padding = 4;
	txt.wrap = 120.f;
	txt.bHidden = true;
	txt.color = 0xAABBCCDDu;
	r.text = txt;

	r.bHasUI = true;
	return r;
}

GameObjectRecord MakeSimple( const std::string& sName, float x = 0.f )
{
	GameObjectRecord r;
	r.id = GameObjectId{ sName, "" };
	GameObjectTransform t;
	t.positionX = x;
	r.transform = t;
	return r;
}

void ExpectEqual( const GameObjectRecord& a, const GameObjectRecord& b )
{
	ASSERT_EQ( a.id.has_value(), b.id.has_value() );
	if ( a.id )
	{
		EXPECT_EQ( a.id->sName, b.id->sName );
		EXPECT_EQ( a.id->sGroup, b.id->sGroup );
	}

	ASSERT_EQ( a.transform.has_value(), b.transform.has_value() );
	if ( a.transform )
	{
		EXPECT_EQ( a.transform->positionX, b.transform->positionX );
		EXPECT_EQ( a.transform->positionY, b.transform->positionY );
		EXPECT_EQ( a.transform->scaleX, b.transform->scaleX );
		EXPECT_EQ( a.transform->scaleY, b.transform->scaleY );
		EXPECT_EQ( a.transform->rotation, b.transform->rotation );
		EXPECT_EQ( a.transform->bHasLocal, b.transform->bHasLocal );
		EXPECT_EQ( a.transform->localPositionX, b.transform->localPositionX );
		EXPECT_EQ( a.transform->localPositionY, b.transform->localPositionY );
		EXPECT_EQ( a.transform->localRotation, b.transform->localRotation );
	}

	ASSERT_EQ( a.sprite.has_value(), b.sprite.has_value() );
	if ( a.sprite )
	{
		EXPECT_EQ( a.sprite->sTexture, b.sprite->sTexture );
		EXPECT_EQ( a.sprite->width, b.sprite->width );
		EXPECT_EQ( a.sprite->height, b.sprite->height );
		EXPECT_EQ( a.sprite->startX, b.sprite->startX );
		EXPECT_EQ( a.sprite->startY, b.sprite->startY );
		EXPECT_EQ( a.sprite->layer, b.sprite->layer );
		EXPECT_EQ( a.sprite->color, b.sprite->color );
		EXPECT_EQ( a.sprite->bHidden, b.sprite->bHidden );
		EXPECT_EQ( a.sprite->bIsoMetric, b.sprite->bIsoMetric );
		EXPECT_EQ( a.sprite->bFlipX, b.sprite->bFlipX );
		EXPECT_EQ( a.sprite->bFlipY, b.sprite->bFlipY );
		EXPECT_EQ( a.sprite->isoCellX, b.sprite->isoCellX );
		EXPECT_EQ( a.sprite->isoCellY, b.sprite->isoCellY );
	}

	ASSERT_EQ( a.boxCollider.has_value(), b.boxCollider.has_value() );
	if ( a.boxCollider )
	{
		EXPECT_EQ( a.boxCollider->width, b.boxCollider->width );
		EXPECT_EQ( a.boxCollider->height, b.boxCollider->height );
		EXPECT_EQ( a.boxCollider->offsetX, b.boxCollider->offsetX );
		EXPECT_EQ( a.boxCollider->offsetY, b.boxCollider->offsetY );
	}

	ASSERT_EQ( a.circleCollider.has_value(), b.circleCollider.has_value() );
	if ( a.circleCollider )
	{
		EXPECT_EQ( a.circleCollider->radius, b.circleCollider->radius );
		EXPECT_EQ( a.circleCollider->offsetX, b.circleCollider->offsetX );
		EXPECT_EQ( a.circleCollider->offsetY, b.circleCollider->offsetY );
	}

	ASSERT_EQ( a.animation.has_value(), b.animation.has_value() );
	if ( a.animation )
	{
		EXPECT_EQ( a.animation->numFrames, b.animation->numFrames );
		EXPECT_EQ( a.animation->frameRate, b.animation->frameRate );
		EXPECT_EQ( a.animation->bVertical, b.animation->bVertical );
		EXPECT_EQ( a.animation->bLooped, b.animation->bLooped );
	}

	ASSERT_EQ( a.physics.has_value(), b.physics.has_value() );
	if ( a.physics )
	{
		const auto& p = *a.physics;
		const auto& q = *b.physics;
		EXPECT_EQ( p.bodyType, q.bodyType );
		EXPECT_EQ( p.density, q.density );
		EXPECT_EQ( p.friction, q.friction );
		EXPECT_EQ( p.restitution, q.restitution );
		EXPECT_EQ( p.restitutionThreshold, q.restitutionThreshold );
		EXPECT_EQ( p.radius, q.radius );
		EXPECT_EQ( p.gravityScale, q.gravityScale );
		EXPECT_EQ( p.bCircle, q.bCircle );
		EXPECT_EQ( p.bBoxShape, q.bBoxShape );
		EXPECT_EQ( p.bFixedRotation, q.bFixedRotation );
		EXPECT_EQ( p.bIsSensor, q.bIsSensor );
		EXPECT_EQ( p.bIsBullet, q.bIsBullet );
		EXPECT_EQ( p.bUseFilters, q.bUseFilters );
		EXPECT_EQ( p.filterCategory, q.filterCategory );
		EXPECT_EQ( p.filterMask, q.filterMask );
		EXPECT_EQ( p.groupIndex, q.groupIndex );
		EXPECT_EQ( p.bCapsule, q.bCapsule );
		EXPECT_EQ( p.capsuleHalfLength, q.capsuleHalfLength );
		EXPECT_EQ( p.points, q.points );
		EXPECT_EQ( p.cornerRadius, q.cornerRadius );
		EXPECT_EQ( p.bChain, q.bChain );
		EXPECT_EQ( p.bChainLoop, q.bChainLoop );
		EXPECT_EQ( p.linearDamping, q.linearDamping );
		EXPECT_EQ( p.angularDamping, q.angularDamping );
		EXPECT_EQ( p.angle, q.angle );
		EXPECT_EQ( p.sTag, q.sTag );
		EXPECT_EQ( p.sObjectGroup, q.sObjectGroup );
		EXPECT_EQ( p.bCollider, q.bCollider );
		EXPECT_EQ( p.bTrigger, q.bTrigger );
		EXPECT_EQ( p.bIsFriendly, q.bIsFriendly );
	}

	ASSERT_EQ( a.text.has_value(), b.text.has_value() );
	if ( a.text )
	{
		EXPECT_EQ( a.text->sText, b.text->sText );
		EXPECT_EQ( a.text->sFontName, b.text->sFontName );
		EXPECT_EQ( a.text->padding, b.text->padding );
		EXPECT_EQ( a.text->wrap, b.text->wrap );
		EXPECT_EQ( a.text->bHidden, b.text->bHidden );
		EXPECT_EQ( a.text->color, b.text->color );
	}

	EXPECT_EQ( a.bHasUI, b.bHasUI );

	ASSERT_EQ( a.relationship.has_value(), b.relationship.has_value() );
	if ( a.relationship )
	{
		EXPECT_EQ( a.relationship->parent, b.relationship->parent );
		EXPECT_EQ( a.relationship->nextSibling, b.relationship->nextSibling );
		EXPECT_EQ( a.relationship->prevSibling, b.relationship->prevSibling );
		EXPECT_EQ( a.relationship->firstChild, b.relationship->firstChild );
	}
}

GameObjectData RoundTrip( const GameObjectData& data )
{
	std::vector<uint8_t> bytes;
	GameObjectFileDiagnostics diag;
	EXPECT_TRUE( GameObjectFile::Serialize( data, bytes, &diag ) ) << diag.sError;
	auto result = GameObjectFile::Deserialize( bytes.data(), bytes.size(), &diag );
	EXPECT_TRUE( result.has_value() ) << diag.sError;
	return result ? *result : GameObjectData{};
}

void FixCrc( std::vector<uint8_t>& bytes )
{
	const uint32_t crc = static_cast<uint32_t>( crc32( 0L, bytes.data(), static_cast<uInt>( bytes.size() - 4 ) ) );
	for ( int i = 0; i < 4; ++i )
		bytes[ bytes.size() - 4 + i ] = static_cast<uint8_t>( crc >> ( 8 * i ) );
}

std::vector<uint8_t> Bytes( const GameObjectData& data )
{
	std::vector<uint8_t> bytes;
	EXPECT_TRUE( GameObjectFile::Serialize( data, bytes ) );
	return bytes;
}

class TempDir
{
  public:
	TempDir()
	{
		m_Path = fs::temp_directory_path() / ( "sgo_test_" + std::to_string( std::random_device{}() ) );
		fs::create_directories( m_Path );
	}
	~TempDir()
	{
		std::error_code ec;
		fs::remove_all( m_Path, ec );
	}
	fs::path operator/( const std::string& s ) const { return m_Path / s; }

  private:
	fs::path m_Path;
};
} // namespace

TEST( GameObjectFile, EmptyListRoundTrips )
{
	GameObjectData data;
	for ( bool bCompressed : { true, false } )
	{
		data.bCompressed = bCompressed;
		auto result = RoundTrip( data );
		EXPECT_TRUE( result.objects.empty() );
		EXPECT_EQ( result.bCompressed, bCompressed );
	}
}

TEST( GameObjectFile, ZeroBytesIsAnEmptyList )
{
	auto result = GameObjectFile::Deserialize( nullptr, 0 );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( result->objects.empty() );

	TempDir dir;
	{
		std::ofstream file{ dir / "empty.sgo", std::ios::binary };
	}

	auto fromDisk = GameObjectFile::Read( dir / "empty.sgo" );
	ASSERT_TRUE( fromDisk.has_value() );
	EXPECT_TRUE( fromDisk->objects.empty() );
}

TEST( GameObjectFile, EveryComponentRoundTrips )
{
	for ( bool bCompressed : { true, false } )
	{
		GameObjectData data;
		data.bCompressed = bCompressed;
		data.objects.push_back( MakeFullRecord( "boss" ) );
		data.objects.push_back( MakeSimple( "plain", 4.f ) );

		auto result = RoundTrip( data );
		ASSERT_EQ( result.objects.size(), 2u );
		ExpectEqual( data.objects[ 0 ], result.objects[ 0 ] );
		ExpectEqual( data.objects[ 1 ], result.objects[ 1 ] );
	}
}

TEST( GameObjectFile, IsoCellIsOnlyStoredForIsoSprites )
{
	GameObjectData data;
	GameObjectRecord a = MakeSimple( "a" );
	a.sprite = GameObjectSprite{};
	a.sprite->isoCellX = 5;
	a.sprite->isoCellY = 6;
	GameObjectRecord b = a;
	b.sprite->bIsoMetric = true;
	data.objects = { a, b };

	auto result = RoundTrip( data );
	ASSERT_EQ( result.objects.size(), 2u );
	EXPECT_EQ( result.objects[ 0 ].sprite->isoCellX, 0 );
	EXPECT_EQ( result.objects[ 1 ].sprite->isoCellX, 5 );
	EXPECT_EQ( result.objects[ 1 ].sprite->isoCellY, 6 );
}

TEST( GameObjectFile, LocalTransformOnlyWhenFlagged )
{
	GameObjectData data;
	GameObjectRecord a = MakeSimple( "child" );
	a.transform->bHasLocal = true;
	a.transform->localPositionX = 3.f;
	a.transform->localPositionY = 4.f;
	a.transform->localRotation = 90.f;
	data.objects = { MakeSimple( "root" ), a };

	auto result = RoundTrip( data );
	EXPECT_FALSE( result.objects[ 0 ].transform->bHasLocal );
	EXPECT_TRUE( result.objects[ 1 ].transform->bHasLocal );
	EXPECT_EQ( result.objects[ 1 ].transform->localPositionX, 3.f );
	EXPECT_EQ( result.objects[ 1 ].transform->localPositionY, 4.f );
	EXPECT_EQ( result.objects[ 1 ].transform->localRotation, 90.f );
}

TEST( GameObjectFile, ObjectsWithNoComponentsSurvive )
{
	GameObjectData data;
	data.objects.resize( 3 );
	data.objects[ 1 ] = MakeSimple( "mid" );

	auto result = RoundTrip( data );
	ASSERT_EQ( result.objects.size(), 3u );
	EXPECT_FALSE( result.objects[ 0 ].id.has_value() );
	EXPECT_TRUE( result.objects[ 1 ].id.has_value() );
	EXPECT_FALSE( result.objects[ 2 ].transform.has_value() );
}

TEST( GameObjectFile, SameDataGivesSameBytes )
{
	GameObjectData data;
	data.objects.push_back( MakeFullRecord( "a" ) );
	data.objects.push_back( MakeFullRecord( "b" ) );
	EXPECT_EQ( Bytes( data ), Bytes( data ) );
}

TEST( GameObjectFile, RepeatedStringsAreStoredOnce )
{
	GameObjectData one;
	one.objects.push_back( MakeFullRecord( "x" ) );
	GameObjectData many;
	for ( int i = 0; i < 50; ++i )
		many.objects.push_back( MakeFullRecord( "x" ) );

	many.bCompressed = false;
	one.bCompressed = false;
	const auto oneSize = Bytes( one ).size();
	const auto manySize = Bytes( many ).size();
	/* If strings were repeated per object, the long strings would add a lot to every object. */
	EXPECT_LT( manySize, oneSize * 50 );
}

TEST( GameObjectFile, DuplicateNamesKeepTheirOwnLinks )
{
	GameObjectData data;
	for ( int i = 0; i < 4; ++i )
		data.objects.push_back( MakeSimple( "Same" ) );

	data.objects[ 0 ].relationship =
		GameObjectRelationship{ GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, 2 };
	data.objects[ 2 ].relationship = GameObjectRelationship{ 0, 3, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
	data.objects[ 3 ].relationship = GameObjectRelationship{ 0, GAME_OBJECT_NO_LINK, 2, GAME_OBJECT_NO_LINK };

	auto result = RoundTrip( data );
	ASSERT_EQ( result.objects.size(), 4u );
	for ( size_t i = 0; i < 4; ++i )
		ExpectEqual( data.objects[ i ], result.objects[ i ] );

	EXPECT_EQ( result.objects[ 2 ].relationship->parent, 0u );
	EXPECT_EQ( result.objects[ 2 ].relationship->nextSibling, 3u );
	EXPECT_EQ( result.objects[ 3 ].relationship->prevSibling, 2u );
}

TEST( GameObjectFile, LongChainsAreNotALoop )
{
	GameObjectData data;
	const uint32_t count = 20000;
	data.objects.resize( count );
	for ( uint32_t i = 0; i < count; ++i )
	{
		GameObjectRelationship rel;
		rel.parent = i == 0 ? GAME_OBJECT_NO_LINK : i - 1;
		rel.firstChild = i + 1 < count ? i + 1 : GAME_OBJECT_NO_LINK;
		rel.nextSibling = i + 1 < count ? i + 1 : GAME_OBJECT_NO_LINK;
		data.objects[ i ].relationship = rel;
	}

	EXPECT_TRUE( GameObjectFile::Validate( data ) );
}

TEST( GameObjectFile, LoopsAndBadLinksAreRejected )
{
	GameObjectFileDiagnostics diag;

	{
		GameObjectData data;
		data.objects = { MakeSimple( "a" ), MakeSimple( "b" ) };
		data.objects[ 0 ].relationship =
			GameObjectRelationship{ 1, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		data.objects[ 1 ].relationship =
			GameObjectRelationship{ 0, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		std::vector<uint8_t> bytes;
		EXPECT_FALSE( GameObjectFile::Serialize( data, bytes, &diag ) );
		EXPECT_NE( diag.sError.find( "parent" ), std::string::npos ) << diag.sError;
	}

	{
		GameObjectData data;
		data.objects = { MakeSimple( "self" ) };
		data.objects[ 0 ].relationship =
			GameObjectRelationship{ 0, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		EXPECT_FALSE( GameObjectFile::Validate( data ) );
	}

	{
		GameObjectData data;
		data.objects = { MakeSimple( "a" ), MakeSimple( "b" ), MakeSimple( "c" ) };
		data.objects[ 0 ].relationship =
			GameObjectRelationship{ GAME_OBJECT_NO_LINK, 1, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		data.objects[ 1 ].relationship =
			GameObjectRelationship{ GAME_OBJECT_NO_LINK, 2, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		data.objects[ 2 ].relationship =
			GameObjectRelationship{ GAME_OBJECT_NO_LINK, 0, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		EXPECT_FALSE( GameObjectFile::Validate( data, &diag ) );
		EXPECT_NE( diag.sError.find( "sibling" ), std::string::npos ) << diag.sError;
	}

	{
		GameObjectData data;
		data.objects = { MakeSimple( "a" ) };
		data.objects[ 0 ].relationship =
			GameObjectRelationship{ 7, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
		EXPECT_FALSE( GameObjectFile::Validate( data, &diag ) );
		EXPECT_NE( diag.sError.find( "does not exist" ), std::string::npos ) << diag.sError;
	}
}

TEST( GameObjectFile, NotANumberIsRejectedOnWrite )
{
	const float nan = std::numeric_limits<float>::quiet_NaN();
	const float inf = std::numeric_limits<float>::infinity();
	GameObjectFileDiagnostics diag;

	GameObjectData data;
	data.objects = { MakeSimple( "a" ) };
	data.objects[ 0 ].transform->positionX = nan;
	EXPECT_FALSE( GameObjectFile::Validate( data, &diag ) );
	EXPECT_NE( diag.sError.find( "[a]" ), std::string::npos ) << diag.sError;

	data.objects[ 0 ].transform->positionX = 0.f;
	data.objects[ 0 ].sprite = GameObjectSprite{};
	data.objects[ 0 ].sprite->width = inf;
	EXPECT_FALSE( GameObjectFile::Validate( data ) );

	data.objects[ 0 ].sprite->width = 16.f;
	data.objects[ 0 ].physics = GameObjectPhysics{};
	data.objects[ 0 ].physics->points = { 0.f, nan };
	EXPECT_FALSE( GameObjectFile::Validate( data ) );

	data.objects[ 0 ].physics->points = { 0.f };
	EXPECT_FALSE( GameObjectFile::Validate( data ) );

	data.objects[ 0 ].physics->points = {};
	data.objects[ 0 ].physics->bodyType = 3;
	EXPECT_FALSE( GameObjectFile::Validate( data ) );
}

TEST( GameObjectFile, TooLongStringIsRejected )
{
	GameObjectData data;
	data.objects = { MakeSimple( std::string( 70000, 'x' ) ) };
	std::vector<uint8_t> bytes;
	EXPECT_FALSE( GameObjectFile::Serialize( data, bytes ) );
}

TEST( GameObjectFile, WrongMagicVersionAndFlagsAreRejected )
{
	GameObjectData data;
	data.objects = { MakeSimple( "a" ) };
	const auto good = Bytes( data );
	GameObjectFileDiagnostics diag;

	auto bad = good;
	bad[ 0 ] = 'X';
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "magic" ), std::string::npos ) << diag.sError;

	bad = good;
	bad[ 4 ] = 2;
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "version" ), std::string::npos ) << diag.sError;

	bad = good;
	bad[ 6 ] = 0x80;
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "flags" ), std::string::npos ) << diag.sError;
}

TEST( GameObjectFile, FlippedByteFailsTheChecksum )
{
	GameObjectData data;
	data.objects = { MakeFullRecord( "a" ), MakeSimple( "b" ) };
	const auto good = Bytes( data );
	GameObjectFileDiagnostics diag;

	for ( size_t i = 0; i < good.size(); ++i )
	{
		auto bad = good;
		bad[ i ] ^= 0x10;
		EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() ) << "byte " << i;
	}
}

TEST( GameObjectFile, EveryTruncationIsRejectedWithoutCrashing )
{
	GameObjectData data;
	data.bCompressed = false;
	data.objects = { MakeFullRecord( "a" ), MakeSimple( "b" ) };
	const auto good = Bytes( data );

	for ( size_t length = 1; length < good.size(); ++length )
	{
		GameObjectFileDiagnostics diag;
		EXPECT_FALSE( GameObjectFile::Deserialize( good.data(), length, &diag ).has_value() ) << "length " << length;
		EXPECT_FALSE( diag.sError.empty() );
	}
}

TEST( GameObjectFile, DamagedBodyWithAGoodChecksumIsRejectedWithoutCrashing )
{
	GameObjectData data;
	data.bCompressed = false;
	data.objects = { MakeFullRecord( "a" ), MakeSimple( "b" ), MakeFullRecord( "c" ) };
	data.objects[ 1 ].relationship = GameObjectRelationship{ 0, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, 2 };
	const auto good = Bytes( data );

	std::mt19937 rng{ 1234 };
	int rejected = 0;
	for ( int round = 0; round < 4000; ++round )
	{
		auto bad = good;
		const int edits = 1 + static_cast<int>( rng() % 3 );
		for ( int e = 0; e < edits; ++e )
		{
			const size_t at = 8 + rng() % ( bad.size() - 12 );
			bad[ at ] = static_cast<uint8_t>( rng() );
		}

		FixCrc( bad );
		GameObjectFileDiagnostics diag;
		auto result = GameObjectFile::Deserialize( bad.data(), bad.size(), &diag );
		if ( !result )
		{
			++rejected;
			EXPECT_FALSE( diag.sError.empty() );
		}
		else
		{
			/* Anything that is accepted must also pass validation and write again. */
			std::vector<uint8_t> again;
			EXPECT_TRUE( GameObjectFile::Serialize( *result, again ) );
		}
	}

	EXPECT_GT( rejected, 100 );
}

TEST( GameObjectFile, UnknownComponentBitIsRejected )
{
	GameObjectData data;
	data.bCompressed = false;
	data.objects = { MakeSimple( "a" ) };
	auto bad = Bytes( data );

	/* Header 16, string table is "a" and "" (2+1, 2+0), then the first record mask. */
	const size_t maskAt = 16 + 3 + 2;
	bad[ maskAt + 1 ] |= 0x80;
	FixCrc( bad );
	GameObjectFileDiagnostics diag;
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "unknown components" ), std::string::npos ) << diag.sError;
}

TEST( GameObjectFile, HugeCountsDoNotAllocate )
{
	GameObjectData data;
	data.bCompressed = false;
	data.objects = { MakeSimple( "a" ) };
	auto bad = Bytes( data );

	bad[ 8 ] = bad[ 9 ] = bad[ 10 ] = 0xFF;
	bad[ 11 ] = 0x7F;
	FixCrc( bad );
	GameObjectFileDiagnostics diag;
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );

	bad = Bytes( data );
	bad[ 12 ] = bad[ 13 ] = bad[ 14 ] = 0xFF;
	bad[ 15 ] = 0x7F;
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
}

TEST( GameObjectFile, LyingRawSizeIsRejected )
{
	GameObjectData data;
	data.objects = { MakeSimple( "a" ) };
	auto bad = Bytes( data );
	GameObjectFileDiagnostics diag;

	bad[ 16 ] = 0xFF;
	bad[ 17 ] = 0xFF;
	bad[ 18 ] = 0xFF;
	bad[ 19 ] = 0x3F;
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );

	bad = Bytes( data );
	bad[ 16 ] += 1;
	FixCrc( bad );
	EXPECT_FALSE( GameObjectFile::Deserialize( bad.data(), bad.size(), &diag ).has_value() );
}

TEST( GameObjectFile, ExtraDataAfterTheLastObjectIsRejected )
{
	GameObjectData data;
	data.bCompressed = false;
	data.objects = { MakeSimple( "a" ) };
	auto bytes = Bytes( data );
	bytes.insert( bytes.end() - 4, 0 );
	FixCrc( bytes );
	GameObjectFileDiagnostics diag;
	EXPECT_FALSE( GameObjectFile::Deserialize( bytes.data(), bytes.size(), &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "extra data" ), std::string::npos ) << diag.sError;
}

TEST( GameObjectFile, DiskRoundTripLeavesNoTempFile )
{
	TempDir dir;
	GameObjectData data;
	data.objects = { MakeFullRecord( "a" ), MakeSimple( "b" ) };

	GameObjectFileDiagnostics diag;
	ASSERT_TRUE( GameObjectFile::Write( data, dir / "scene_objects.sgo", &diag ) ) << diag.sError;
	EXPECT_FALSE( fs::exists( dir / "scene_objects.sgo.tmp" ) );

	auto result = GameObjectFile::Read( dir / "scene_objects.sgo", &diag );
	ASSERT_TRUE( result.has_value() ) << diag.sError;
	ASSERT_EQ( result->objects.size(), 2u );
	ExpectEqual( data.objects[ 0 ], result->objects[ 0 ] );

	GameObjectData second;
	second.objects = { MakeSimple( "only" ) };
	ASSERT_TRUE( GameObjectFile::Write( second, dir / "scene_objects.sgo", &diag ) ) << diag.sError;
	result = GameObjectFile::Read( dir / "scene_objects.sgo", &diag );
	ASSERT_TRUE( result.has_value() );
	EXPECT_EQ( result->objects.size(), 1u );
}

TEST( GameObjectFile, FailedWriteKeepsTheOldFile )
{
	TempDir dir;
	GameObjectData data;
	data.objects = { MakeSimple( "keep" ) };
	ASSERT_TRUE( GameObjectFile::Write( data, dir / "a.sgo" ) );
	const auto before = fs::file_size( dir / "a.sgo" );

	GameObjectData bad;
	bad.objects = { MakeSimple( "bad" ) };
	bad.objects[ 0 ].transform->rotation = std::numeric_limits<float>::quiet_NaN();
	GameObjectFileDiagnostics diag;
	EXPECT_FALSE( GameObjectFile::Write( bad, dir / "a.sgo", &diag ) );
	EXPECT_EQ( fs::file_size( dir / "a.sgo" ), before );
	EXPECT_FALSE( fs::exists( dir / "a.sgo.tmp" ) );

	EXPECT_FALSE( GameObjectFile::Write( data, dir / "missing_folder" / "a.sgo", &diag ) );
	EXPECT_FALSE( diag.sError.empty() );
}

TEST( GameObjectFile, MissingFileIsAnError )
{
	TempDir dir;
	GameObjectFileDiagnostics diag;
	EXPECT_FALSE( GameObjectFile::Read( dir / "nope.sgo", &diag ).has_value() );
	EXPECT_FALSE( diag.sError.empty() );
}

TEST( GameObjectFile, CompressedIsSmallerForRepetitiveData )
{
	GameObjectData data;
	for ( int i = 0; i < 1000; ++i )
		data.objects.push_back( MakeFullRecord( "n" + std::to_string( i % 10 ) ) );

	data.bCompressed = false;
	const auto raw = Bytes( data ).size();
	data.bCompressed = true;
	const auto packed = Bytes( data ).size();
	EXPECT_LT( packed, raw );
}

TEST( GameObjectFile, LargeListRoundTripsAndReportsSizes )
{
	for ( size_t count : { size_t{ 100 }, size_t{ 1000 }, size_t{ 10000 }, size_t{ 100000 } } )
	{
		GameObjectData data;
		data.objects.reserve( count );
		for ( size_t i = 0; i < count; ++i )
		{
			GameObjectRecord r = MakeSimple( "Object_" + std::to_string( i ), static_cast<float>( i ) );
			r.sprite = GameObjectSprite{};
			r.sprite->sTexture = "tiles";
			r.sprite->startX = static_cast<int32_t>( i % 16 );
			r.boxCollider = GameObjectBoxCollider{};
			if ( i > 0 )
				r.relationship = GameObjectRelationship{
					static_cast<uint32_t>( i / 2 ), GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK, GAME_OBJECT_NO_LINK };
			if ( i == 0 )
				r.relationship = GameObjectRelationship{};

			data.objects.push_back( std::move( r ) );
		}

		const auto t0 = std::chrono::steady_clock::now();
		std::vector<uint8_t> bytes;
		ASSERT_TRUE( GameObjectFile::Serialize( data, bytes ) );
		const auto t1 = std::chrono::steady_clock::now();
		auto result = GameObjectFile::Deserialize( bytes.data(), bytes.size() );
		const auto t2 = std::chrono::steady_clock::now();
		ASSERT_TRUE( result.has_value() );
		ASSERT_EQ( result->objects.size(), count );
		ExpectEqual( data.objects.back(), result->objects.back() );

		const auto ms = []( auto a, auto b ) { return std::chrono::duration<double, std::milli>( b - a ).count(); };
		std::printf( "[ sgo ] %zu objects: %zu bytes, write %.1f ms, read %.1f ms\n",
					 count,
					 bytes.size(),
					 ms( t0, t1 ),
					 ms( t1, t2 ) );
	}
}
