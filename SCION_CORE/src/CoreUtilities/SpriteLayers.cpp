#include "Core/CoreUtilities/SpriteLayers.h"

#include <fmt/format.h>
#include <algorithm>
#include <cctype>

namespace Scion::Core
{
namespace
{
bool EqualsNoCase( const std::string& a, const std::string& b )
{
	if ( a.size() != b.size() )
		return false;

	for ( std::size_t i{ 0 }; i < a.size(); ++i )
	{
		if ( std::tolower( static_cast<unsigned char>( a[ i ] ) ) !=
			 std::tolower( static_cast<unsigned char>( b[ i ] ) ) )
		{
			return false;
		}
	}

	return true;
}
} // namespace

const Scion::Utilities::SpriteLayerParams* SpriteLayers::FindByName( const std::string& sName ) const
{
	auto itr = std::ranges::find_if( m_Layers,
									 [ & ]( const auto& layer ) { return EqualsNoCase( layer.sLayerName, sName ); } );

	return itr != m_Layers.end() ? &( *itr ) : nullptr;
}

const Scion::Utilities::SpriteLayerParams* SpriteLayers::FindByValue( int value ) const
{
	auto itr = std::ranges::find( m_Layers, value, &Scion::Utilities::SpriteLayerParams::layer );
	return itr != m_Layers.end() ? &( *itr ) : nullptr;
}

bool SpriteLayers::ValidateName( const std::string& sName, int ignoreValue, std::string& sError ) const
{
	if ( sName.empty() )
	{
		sError = "The layer name cannot be empty.";
		return false;
	}

	if ( std::isspace( static_cast<unsigned char>( sName.front() ) ) ||
		 std::isspace( static_cast<unsigned char>( sName.back() ) ) )
	{
		sError = "The layer name cannot start or end with a space.";
		return false;
	}

	if ( sName.size() > MAX_SPRITE_LAYER_NAME_LENGTH )
	{
		sError = fmt::format( "The layer name cannot be longer than {} characters.", MAX_SPRITE_LAYER_NAME_LENGTH );
		return false;
	}

	for ( const auto& layer : m_Layers )
	{
		if ( layer.layer != ignoreValue && EqualsNoCase( layer.sLayerName, sName ) )
		{
			sError = fmt::format( "A layer named [{}] already exists.", sName );
			return false;
		}
	}

	return true;
}

bool SpriteLayers::IsValidName( const std::string& sName, std::string& sError ) const
{
	return ValidateName( sName, -1, sError );
}

bool SpriteLayers::IsValidValue( int value, std::string& sError ) const
{
	if ( value < MIN_SPRITE_LAYER || value > MAX_SPRITE_LAYER )
	{
		sError = fmt::format( "The layer value must be between {} and {}.", MIN_SPRITE_LAYER, MAX_SPRITE_LAYER );
		return false;
	}

	if ( FindByValue( value ) )
	{
		sError = fmt::format( "The layer value [{}] is already used.", value );
		return false;
	}

	return true;
}

bool SpriteLayers::AddLayer( const std::string& sName, int value, std::string& sError )
{
	if ( !IsValidName( sName, sError ) || !IsValidValue( value, sError ) )
		return false;

	m_Layers.push_back( Scion::Utilities::SpriteLayerParams{ .sLayerName = sName, .layer = value } );
	std::ranges::sort( m_Layers, []( const auto& a, const auto& b ) { return a.layer < b.layer; } );

	return true;
}

bool SpriteLayers::RenameLayer( int value, const std::string& sNewName, std::string& sError )
{
	auto itr = std::ranges::find( m_Layers, value, &Scion::Utilities::SpriteLayerParams::layer );
	if ( itr == m_Layers.end() )
	{
		sError = fmt::format( "No layer with the value [{}] exists.", value );
		return false;
	}

	if ( !ValidateName( sNewName, value, sError ) )
		return false;

	itr->sLayerName = sNewName;
	return true;
}

bool SpriteLayers::RemoveLayer( int value )
{
	return std::erase_if( m_Layers, [ value ]( const auto& layer ) { return layer.layer == value; } ) > 0;
}

int SpriteLayers::GetNextFreeValue() const
{
	if ( m_Layers.empty() )
		return MIN_SPRITE_LAYER;

	const int highest{ m_Layers.back().layer };
	const int nextStep{ ( ( highest / SPRITE_LAYER_STEP ) + 1 ) * SPRITE_LAYER_STEP };
	if ( nextStep <= MAX_SPRITE_LAYER && !FindByValue( nextStep ) )
		return nextStep;

	for ( int value{ MIN_SPRITE_LAYER }; value <= MAX_SPRITE_LAYER; ++value )
	{
		if ( !FindByValue( value ) )
			return value;
	}

	return -1;
}

void SpriteLayers::Clear()
{
	m_Layers.clear();
}

std::string SpriteLayers::SanitizeName( const std::string& sName )
{
	std::string sResult{ sName };
	while ( !sResult.empty() && std::isspace( static_cast<unsigned char>( sResult.back() ) ) )
	{
		sResult.pop_back();
	}

	std::size_t start{ 0 };
	while ( start < sResult.size() && std::isspace( static_cast<unsigned char>( sResult[ start ] ) ) )
	{
		++start;
	}
	sResult.erase( 0, start );

	if ( sResult.size() > MAX_SPRITE_LAYER_NAME_LENGTH )
	{
		sResult.resize( MAX_SPRITE_LAYER_NAME_LENGTH );
		while ( !sResult.empty() && std::isspace( static_cast<unsigned char>( sResult.back() ) ) )
		{
			sResult.pop_back();
		}
	}

	if ( sResult.empty() )
	{
		sResult = "Layer";
	}

	return sResult;
}

std::string SpriteLayers::MakeUniqueName( const std::string& sBase ) const
{
	// Leave room for the suffix.
	std::string sName{ SanitizeName( sBase ) };
	if ( sName.size() > MAX_SPRITE_LAYER_NAME_LENGTH - 8 )
	{
		sName = SanitizeName( sName.substr( 0, MAX_SPRITE_LAYER_NAME_LENGTH - 8 ) );
	}

	if ( !FindByName( sName ) )
		return sName;

	for ( int suffix{ 1 };; ++suffix )
	{
		std::string sCandidate{ fmt::format( "{}_{}", sName, suffix ) };
		if ( !FindByName( sCandidate ) )
			return sCandidate;
	}
}

} // namespace Scion::Core
