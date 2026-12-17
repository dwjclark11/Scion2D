#pragma once
#include "ScionUtilities/HelperUtilities.h"

namespace Scion::Core
{
constexpr int MIN_SPRITE_LAYER{ 0 };
constexpr int MAX_SPRITE_LAYER{ 255 };
/* Tool previews always draw above every project layer. */
constexpr int PREVIEW_SPRITE_LAYER{ MAX_SPRITE_LAYER + 1 };
constexpr std::size_t MAX_SPRITE_LAYER_NAME_LENGTH{ 64 };
/* Spacing used when suggesting the next layer value so layers can be inserted later. */
constexpr int SPRITE_LAYER_STEP{ 10 };

/*
 * @brief The project wide list of named render layers. The layer value is the permanent identity
 * of a layer and is what gets stored on sprites and tiles. The name is only a label.
 */
class SpriteLayers
{
  public:
	/* @brief Returns all layers, always sorted by value (lowest first). */
	inline const std::vector<Scion::Utilities::SpriteLayerParams>& GetLayers() const { return m_Layers; }

	/* @brief Case insensitive name lookup. Returns nullptr if not found. */
	const Scion::Utilities::SpriteLayerParams* FindByName( const std::string& sName ) const;
	const Scion::Utilities::SpriteLayerParams* FindByValue( int value ) const;

	/*
	 * @brief Adds a new layer. Fails if the name or value is invalid or already used.
	 * @param sError Filled with a message the user can read when this returns false.
	 */
	bool AddLayer( const std::string& sName, int value, std::string& sError );

	/* @brief Renames the layer with the given value. The value never changes. */
	bool RenameLayer( int value, const std::string& sNewName, std::string& sError );

	/* @brief Removes the definition only. Nothing that uses the value is touched. */
	bool RemoveLayer( int value );

	/*
	 * @brief Suggests a value for a new layer. Prefers the next step above the highest
	 * value, then falls back to the lowest free value.
	 * @return The value or -1 if every value in range is used.
	 */
	int GetNextFreeValue() const;

	/* @brief Checks the name rules: not empty, no edge spaces, max length, unique (case insensitive). */
	bool IsValidName( const std::string& sName, std::string& sError ) const;

	/* @brief Checks the value rules: within range and unique. */
	bool IsValidValue( int value, std::string& sError ) const;

	inline bool IsEmpty() const { return m_Layers.empty(); }
	void Clear();

	/* @brief Trims the edges and caps the length so a name passes the name rules (uniqueness aside). */
	static std::string SanitizeName( const std::string& sName );

	/* @brief Makes a name that satisfies the name rules and is not used yet, based on sBase. */
	std::string MakeUniqueName( const std::string& sBase ) const;

  private:
	bool ValidateName( const std::string& sName, int ignoreValue, std::string& sError ) const;

  private:
	std::vector<Scion::Utilities::SpriteLayerParams> m_Layers;
};

} // namespace Scion::Core
