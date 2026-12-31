#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Scion::Core::Loaders
{

/* Link value for "no object" in the relationship of a game object. */
inline constexpr uint32_t GAME_OBJECT_NO_LINK{ 0xFFFFFFFFu };

struct GameObjectId
{
	std::string sName{};
	std::string sGroup{};
};

/* The local values are only stored when the object has a parent. */
struct GameObjectTransform
{
	float positionX{ 0.f };
	float positionY{ 0.f };
	float scaleX{ 1.f };
	float scaleY{ 1.f };
	float rotation{ 0.f };
	bool bHasLocal{ false };
	float localPositionX{ 0.f };
	float localPositionY{ 0.f };
	float localRotation{ 0.f };
};

/* UVs are never stored. They are rebuilt from the texture when the sprite is loaded. */
struct GameObjectSprite
{
	std::string sTexture{};
	float width{ 16.f };
	float height{ 16.f };
	int32_t startX{ 0 };
	int32_t startY{ 0 };
	int32_t layer{ 0 };
	/* RGBA packed, red is the top byte. */
	uint32_t color{ 0xFFFFFFFFu };
	bool bHidden{ false };
	bool bIsoMetric{ false };
	bool bFlipX{ false };
	bool bFlipY{ false };
	int32_t isoCellX{ 0 };
	int32_t isoCellY{ 0 };
};

struct GameObjectBoxCollider
{
	int32_t width{ 4 };
	int32_t height{ 4 };
	float offsetX{ 0.f };
	float offsetY{ 0.f };
};

struct GameObjectCircleCollider
{
	float radius{ 4.f };
	float offsetX{ 0.f };
	float offsetY{ 0.f };
};

struct GameObjectAnimation
{
	uint16_t numFrames{ 1 };
	uint16_t frameRate{ 1 };
	bool bVertical{ false };
	bool bLooped{ false };
};

/*
 * Position, scale, box size and offset are not stored. Physics init overwrites them from the transform and the
 * collider of the object every time. Radius is stored because a capsule uses it as the cap radius.
 */
struct GameObjectPhysics
{
	/* 0 static, 1 kinematic, 2 dynamic. */
	uint8_t bodyType{ 0 };
	float density{ 1.f };
	float friction{ 0.2f };
	float restitution{ 0.2f };
	float restitutionThreshold{ 1.f };
	float radius{ 0.f };
	float gravityScale{ 1.f };
	bool bCircle{ false };
	bool bBoxShape{ true };
	bool bFixedRotation{ true };
	bool bIsSensor{ false };
	bool bIsBullet{ false };
	bool bUseFilters{ false };
	uint16_t filterCategory{ 0 };
	uint16_t filterMask{ 0 };
	int16_t groupIndex{ 0 };
	bool bCapsule{ false };
	float capsuleHalfLength{ 0.f };
	/* Polygon or chain points, as pairs of x and y. */
	std::vector<float> points{};
	float cornerRadius{ 0.f };
	bool bChain{ false };
	bool bChainLoop{ false };
	float linearDamping{ 0.f };
	float angularDamping{ 0.f };
	float angle{ 0.f };
	std::string sTag{};
	std::string sObjectGroup{};
	bool bCollider{ false };
	bool bTrigger{ false };
	bool bIsFriendly{ false };
};

struct GameObjectText
{
	std::string sText{};
	std::string sFontName{ "pixel-32" };
	int32_t padding{ 0 };
	float wrap{ -1.f };
	bool bHidden{ false };
	uint32_t color{ 0xFFFFFFFFu };
};

/* Ranges are in LightLimits.h. Type is 0 for a point light and 1 for a spot light. */
struct GameObjectLight
{
	uint8_t type{ 0 };
	float colorR{ 1.f };
	float colorG{ 1.f };
	float colorB{ 1.f };
	float intensity{ 1.f };
	float radius{ 128.f };
	float falloff{ 2.f };
	float offsetX{ 0.f };
	float offsetY{ 0.f };
	float height{ 0.f };
	float direction{ 0.f };
	float innerAngle{ 20.f };
	float outerAngle{ 35.f };
	bool bEnabled{ true };
	bool bCastsShadows{ false };
};

/* Links are indices into GameObjectData::objects, or GAME_OBJECT_NO_LINK. */
struct GameObjectRelationship
{
	uint32_t parent{ GAME_OBJECT_NO_LINK };
	uint32_t nextSibling{ GAME_OBJECT_NO_LINK };
	uint32_t prevSibling{ GAME_OBJECT_NO_LINK };
	uint32_t firstChild{ GAME_OBJECT_NO_LINK };
};

/* A component is in the file when its optional has a value. Names do not have to be unique. */
struct GameObjectRecord
{
	std::optional<GameObjectId> id{};
	std::optional<GameObjectTransform> transform{};
	std::optional<GameObjectSprite> sprite{};
	std::optional<GameObjectBoxCollider> boxCollider{};
	std::optional<GameObjectCircleCollider> circleCollider{};
	std::optional<GameObjectAnimation> animation{};
	std::optional<GameObjectPhysics> physics{};
	std::optional<GameObjectText> text{};
	bool bHasUI{ false };
	std::optional<GameObjectRelationship> relationship{};
	std::optional<GameObjectLight> light{};
};

struct GameObjectData
{
	/* File option, not content. Read sets it from the header, Write honors it. Off gives a debug file. */
	bool bCompressed{ true };
	std::vector<GameObjectRecord> objects{};
};

struct GameObjectFileDiagnostics
{
	std::string sError{};
	std::vector<std::string> warnings{};
};

/* Pure data file IO for the .sgo game object format. No entities, no logger. */
class GameObjectFile
{
  public:
	/* Version 2 added the light component. Version 1 files are still read. */
	static constexpr uint16_t FORMAT_VERSION{ 2 };
	static constexpr uint16_t OLDEST_READABLE_VERSION{ 1 };
	static constexpr size_t MAX_POINTS{ 1024 };

	/**
	 * @brief Writes the objects to a temp file, then renames it over the target.
	 * The same data always gives the same bytes.
	 * @return false on invalid data or an IO failure. pDiag->sError says why.
	 */
	static bool Write( const GameObjectData& data, const std::filesystem::path& path,
					   GameObjectFileDiagnostics* pDiag = nullptr );

	/**
	 * @brief Reads and validates a game object file. A 0 byte file is an empty list.
	 * @return std::nullopt on any error. Never throws and never crashes on bad input.
	 */
	static std::optional<GameObjectData> Read( const std::filesystem::path& path,
											   GameObjectFileDiagnostics* pDiag = nullptr );

	static bool Serialize( const GameObjectData& data, std::vector<uint8_t>& outBytes,
						   GameObjectFileDiagnostics* pDiag = nullptr );

	static std::optional<GameObjectData> Deserialize( const uint8_t* pBytes, size_t size,
													  GameObjectFileDiagnostics* pDiag = nullptr );

	/**
	 * @brief Checks the data the same way Serialize and Deserialize do, without writing anything.
	 * Finite numbers, links in range, no parent or sibling loops, sane sizes.
	 */
	static bool Validate( const GameObjectData& data, GameObjectFileDiagnostics* pDiag = nullptr );
};

} // namespace Scion::Core::Loaders
