#pragma once

namespace Scion::Core::ECS
{
class Entity;
}

namespace Scion::Editor::Events
{
enum class EFileAction
{
	Delete,
	Copy,
	Cut,
	Paste,
	Rename,
	FileDropped,
	NoAction
};

struct FileEvent
{
	EFileAction eAction{ EFileAction::NoAction };
	std::string sFilepath{};
	// Screen space position of a dropped file, only valid when bHasDropPosition is set
	float dropX{ 0.f };
	float dropY{ 0.f };
	bool bHasDropPosition{ false };
};

struct CloseEditorEvent
{
	bool bClose{ true };
};

enum class EProjectModal
{
	New,
	Open
};

/* Ask the project modals to open. */
struct OpenProjectModalEvent
{
	EProjectModal eModal{ EProjectModal::New };
};

enum class EProjectSwitchType
{
	Create,
	Open
};

/*
 * Ask the application to close the current project and create or open another one.
 * Create: sName is the project name and sPath is the location folder.
 * Open: sPath is the full path to the .s2dprj file.
 */
struct ProjectSwitchRequestEvent
{
	EProjectSwitchType eType{ EProjectSwitchType::Open };
	std::string sName{};
	std::string sPath{};
};

/* Sent back by the application when a project switch has finished. */
struct ProjectSwitchResultEvent
{
	bool bSuccess{ false };
	std::string sError{};
};


/* The logical game viewport changed. Sent when the window size in Project Settings changes. */
struct ViewportSizeChangedEvent
{
	int width{ 0 };
	int height{ 0 };
};

struct SwitchEntityEvent
{
	Scion::Core::ECS::Entity* pEntity{ nullptr };
};

enum class EContentCreateAction
{
	/* Create a new folder. */
	Folder,
	/* Create a new lua file with S2D_Class */
	LuaClass,
	/* Create a new lua file with an empty lua table. TableName = {} */
	LuaTable,
	/* Create a new lua file with S2D_Class that has a Scion State class implementation. */
	LuaStateClass,
	/* Create an empty lua file.*/
	EmptyLuaFile,

	NoAction
};

struct ContentCreateEvent
{
	EContentCreateAction eAction{ EContentCreateAction::NoAction };
	std::string sFilepath{};
};

struct NameChangeEvent
{
	std::string sOldName{};
	std::string sNewName{};
	Scion::Core::ECS::Entity* pEntity{ nullptr };
};

enum class EComponentType
{
	Transform,
	Sprite,
	Physics,
	Text,
	BoxCollider,
	CircleCollider,
	RigidBody,
	Animation,
	Tile,
	UI,
	Light,
	NoType
};

struct AddComponentEvent
{
	Scion::Core::ECS::Entity* pEntity{ nullptr };
	EComponentType eType{ EComponentType::NoType };
};

EComponentType GetComponentTypeFromStr( const std::string& componentStr );
std::string GetComponentStrFromType( EComponentType eType );

} // namespace Scion::Editor::Events
