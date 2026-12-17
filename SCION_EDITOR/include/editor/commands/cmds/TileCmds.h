#pragma once

namespace Scion::Editor
{
struct Tile;
class SceneObject;

/*
 * Deletes every tile on one layer value of a scene. The layer definition is not touched.
 * The command is created after the tiles were removed, so tilesRemoved holds what to restore on undo.
 */
struct ClearTileLayerCmd
{
	SceneObject* pSceneObject{ nullptr };
	std::vector<Tile> tilesRemoved;
	int layer{ -1 };

	void undo();
	void redo();
};

} // namespace Scion::Editor
