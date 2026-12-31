#pragma once
#include <sol/sol.hpp>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <SDL3_mixer/SDL_mixer.h>

using Cursor = std::shared_ptr<struct SDL_Cursor>;

namespace Scion::Utilities
{
enum class AssetType;
}

namespace Scion::Core
{
class Prefab;
}

namespace Scion::Rendering
{
class Texture;
class Shader;
class Font;
} // namespace Scion::Rendering

namespace Scion::Sounds
{
class Audio;
enum class AudioType;
} // namespace Scion::Sounds

namespace Scion::Resources
{

class AssetManager
{
  public:
	AssetManager( bool bEnableFilewatcher = false );
	~AssetManager();

	bool CreateDefaultFonts();

	/*
	 * @brief Removes the loaded assets from memory. Built-in textures, default fonts, shaders and
	 * cursors are kept. No files are touched on disk.
	 */
	void ClearAssets();

	/*
	 * @brief Checks to see if the texture exists, and if not, creates and loads the texture into the
	 * asset manager.
	 * @param An std::string for the texture name to be use as the key.
	 * @param An std::string for the texture file path to be loaded.
	 * @param A bool value to determine if it is pixel art. That controls the type of Min/Mag filter to
	 * use.
	 * @param A bool value to determine if the texture is being used as a tileset.
	 * @return Returns true if the texture was created and loaded successfully, false otherwise.
	 */
	bool AddTexture( const std::string& textureName, const std::string& texturePath, bool pixelArt = true,
					 bool bTileset = false );

	/*
	 * @brief Checks to see if the texture exists, and if not, creates and loads the texture into the asset manager.
	 * @param std::string for the texture name to be used as the key.
	 * @param const unsigned char* this is the image data needed to be converted to an OpenGL texture.
	 * @param size_t length, this is the size of the image data array passed in.
	 * @param A bool value to determine if it is pixel art. That controls the type of Min/Mag filter to use.
	 * @param A bool value to determine if the texture is being used as a tileset.
	 * @return Returns true if the texture was created and loaded successfully, false otherwise.
	 */
	bool AddTextureFromMemory( const std::string& textureName, const unsigned char* imageData, size_t length,
							   bool pixelArt = true, bool bTileset = false );
	/*
	 * @brief Checks to see if the texture exists based on the name and returns a std::shared_ptr<Texture>.
	 * @param An std::string for the texture name to lookup.
	 * @return Returns the desired texture if it exists, else returns nullptr
	 */
	Scion::Rendering::Texture* GetTexture( const std::string& textureName );

	/*
	 * @brief Creates the built-in flat normal texture (1x1, RGBA 128 128 255 255) that every sprite without a
	 * normal map uses. It is hidden from the asset browser and is never packaged. Safe to call twice.
	 * @return Returns true if the texture exists after the call.
	 */
	bool AddDefaultNormalTexture();

	/*
	 * @brief The normal map of the texture "hero" is the texture "hero_n". It is used only when it has exactly the
	 * same width and height as the diffuse texture. Otherwise the default normal is returned. A size mismatch is
	 * logged once per texture. The result is cached and the cache is cleared when textures change.
	 * @param The name of the diffuse texture.
	 * @return Returns the normal texture to use, or nullptr if the default normal was never created.
	 */
	Scion::Rendering::Texture* ResolveNormalTexture( const std::string& sTextureName );

	/*
	 * @brief Returns the built-in flat normal texture, or nullptr if it was never created.
	 */
	Scion::Rendering::Texture* GetDefaultNormalTexture();

	/*
	 * @brief Get the names of all the textures that are flagged as tilesets.
	 * @return Returns a vector of strings.
	 */
	std::vector<std::string> GetTilesetNames() const;

	/*
	 * @brief Checks to see if the font exists, and if not, creates and loads the font into the
	 * asset manager.
	 * @param An std::string for the font name to be use as the key.
	 * @param An std::string for the texture file path to be loaded.
	 * @param A float for the font size
	 * @return Returns true if the font was created and loaded successfully, false otherwise.
	 */
	bool AddFont( const std::string& fontName, const std::string& fontPath, float fontSize = 32.f );

	/*
	 * @brief Checks to see if the font exists, and if not, creates and loads the font into the
	 * asset manager.
	 * @param An std::string for the font name to be use as the key.
	 * @param An unsigned char* of the font data
	 * @param A float for the font size
	 * @return Returns true if the font was created and loaded successfully, false otherwise.
	 */
	bool AddFontFromMemory( const std::string& fontName, unsigned char* fontData, float fontSize = 32.f );

	/*
	 * @brief Same as above, but the length is known, so an empty buffer is rejected.
	 * The font is baked into an atlas, so the buffer is not needed after the call.
	 */
	bool AddFontFromMemory( const std::string& fontName, std::span<const unsigned char> fontData,
							float fontSize = 32.f );

	/*
	 * @brief Checks to see if the font exists based on the name and returns a std::shared_ptr<Font>.
	 * @param An std::string for the font name to lookup.
	 * @return Returns the desired font if it exists, else returns nullptr
	 */
	Scion::Rendering::Font* GetFont( const std::string& fontName );

	/*
	 * @brief Checks to see if the Shader exists, and if not, creates and loads the Shader into the
	 * asset manager.
	 * @param An std::string for the shader name to be use as the key.
	 * @param An std::string for the vertex shader file path to be loaded.
	 * @param An std::string for the fragment shader file path to be loaded.
	 * @return Returns true if the shader was created and loaded successfully, false otherwise.
	 */
	bool AddShader( const std::string& shaderName, const std::string& vertexPath, const std::string& fragmentPath );

	/*
	 * @brief Checks to see if the Shader exists, and if not, creates and loads the Shader into the
	 * asset manager.
	 * @param An std::string for the shader name to be use as the key.
	 * @param A const char* for the vertex shader memory to be loaded.
	 * @param A const char* for the fragment shader memory to be loaded.
	 * @return Returns true if the shader was created and loaded successfully, false otherwise.
	 */
	bool AddShaderFromMemory( const std::string& shaderName, const char* vertexShader, const char* fragmentShader );

	/*
	 * @brief Checks to see if the shader exists based on the name and returns shared_ptr<Shader>.
	 * @param An std::string for the shader name to lookup.
	 * @return Returns the desired shader if it exists, else returns nullptr
	 */
	Scion::Rendering::Shader* GetShader( const std::string& shaderName );

	bool AddAudio( const std::string& audioName, const std::string& filepath, Scion::Sounds::AudioType eType );
	/*
	 * The bytes are copied into the Audio object, so the caller can free its buffer right after the call.
	 */
	bool AddAudioFromMemory( const std::string& audioName, const unsigned char* audioData, size_t dataSize,
							 Scion::Sounds::AudioType eType );

	Scion::Sounds::Audio* GetAudio( const std::string& audioName );

	std::string GetAssetFilepath( const std::string& sAssetName, Scion::Utilities::AssetType eAssetType );

	bool AddPrefab( const std::string& sPrefabName, std::unique_ptr<Scion::Core::Prefab> pPrefab );

	Scion::Core::Prefab* GetPrefab( const std::string& sPrefabName );

	bool AddCursor( const std::string& sCursorName, const std::string& sCursorPath );
	bool AddCursorFromMemory( const std::string& sCursorName, unsigned char* cursorData, size_t dataSize );
	SDL_Cursor* GetCursor( const std::string& sCursorName );

	inline const std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Texture>>& GetAllTextures() const
	{
		return m_mapTextures;
	}

	inline const std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Shader>>& GetAllShaders() const
	{
		return m_mapShader;
	}

	inline const std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Font>>& GetAllFonts() const
	{
		return m_mapFonts;
	}

	inline const std::unordered_map<std::string, std::unique_ptr<Scion::Core::Prefab>>& GetAllPrefabs() const
	{
		return m_mapPrefabs;
	}

	inline const std::unordered_map<std::string, std::unique_ptr<Scion::Sounds::Audio>>& GetAllAudio() const
	{
		return m_mapAudio;
	}

	/*
	 * @brief Grab all the asset key names for the specific asset type.
	 * @param Takes in an enum for the desired AssetType.
	 * @return Returns an std::vector of strings of the asset names.
	 */
	std::vector<std::string> GetAssetKeyNames( Scion::Utilities::AssetType eAssetType ) const;

	/*
	 * @brief Try to change the name of the asset based on the asset type.
	 * @param std::string of the old asset name.
	 * @param std::string of the new asset name.
	 * @param An enum of the asset type.
	 * @return Returns true if the name was changed successfully, false otherwise.
	 */
	bool ChangeAssetName( const std::string& sOldName, const std::string& sNewName,
						  Scion::Utilities::AssetType eAssetType );

	/*
	 * @brief Checks to see if the asset exists.
	 * @param std::string of the name to check.
	 * @param an enum of the asset type to check.
	 * @return Returns true if the asset exists, false otherwise.
	 */
	bool CheckHasAsset( const std::string& sNameCheck, Scion::Utilities::AssetType eAssetType );

	/*
	 * @brief Checks to see if the asset exists based on it's name and type. Then deletes the asset.
	 * @param std::string of the name to check.
	 * @param an enum of the asset type to check.
	 * @return Returns true if the asset was deleted successfully, false otherwise.
	 */
	bool DeleteAsset( const std::string& sAssetName, Scion::Utilities::AssetType eAssetType );

	/**
	 * @brief Searches for an asset by file path across textures, music, and sound effects
	 * and deletes the matching asset if found.
	 * @brief The function iterates through internal maps of loaded textures, music tracks,
	 * and sound effects, comparing each asset's path or filename with the given path.
	 * If a match is found, the corresponding asset is deleted using the appropriate type.
	 *
	 * @param sAssetPath The full path or filename of the asset to delete.
	 * @return true if the asset is not found or successfully deleted; false if deletion fails.
	 */
	bool DeleteAssetFromPath( const std::string& sAssetPath );

	/*
	 * Binds the AssetManager functionality to the lua state.
	 * @param takes in the sol::state& for binding to lua.
	 * @param also takes in the registry. The Asset Manager for lua should already exist in the
	 * main registry.
	 */
	static void CreateLuaAssetManager( sol::state& lua );

	void Update();

  private:
	void FileWatcher();

	struct AssetWatchParams
	{
		std::string sAssetName{};
		std::string sFilepath{};
		std::filesystem::file_time_type lastWrite;
		Scion::Utilities::AssetType eType{};
		bool bDirty{ false };
	};

	void ClearNormalCache();

	void ReloadAsset( const AssetWatchParams& assetParams );
	void ReloadTexture( const std::string& sTextureName );
	void ReloadFont( const std::string& sFontName );
	void ReloadShader( const std::string& sShaderName );

  private:
	std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Texture>> m_mapTextures;
	std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Shader>> m_mapShader;
	std::unordered_map<std::string, std::unique_ptr<Scion::Rendering::Font>> m_mapFonts;
	std::unordered_map<std::string, std::unique_ptr<Scion::Sounds::Audio>> m_mapAudio;
	std::unordered_map<std::string, std::unique_ptr<Scion::Core::Prefab>> m_mapPrefabs;

	std::unordered_map<std::string, Cursor> m_mapCursors;

	// Diffuse texture name to the name of the normal map to use, empty for the default normal
	std::unordered_map<std::string, std::string> m_NormalCache;
	std::unordered_set<std::string> m_WarnedNormalMismatch;

	std::vector<AssetWatchParams> m_FilewatchParams;

	std::atomic<bool> m_bFileWatcherRunning;
	std::jthread m_WatchThread;
	std::mutex m_CallbackMutex;
	std::shared_mutex m_AssetMutex;
};
} // namespace Scion::Resources
