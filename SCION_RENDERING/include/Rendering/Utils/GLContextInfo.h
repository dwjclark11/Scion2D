#pragma once
#include <string>

namespace Scion::Rendering
{
constexpr int SCION_GL_VERSION_MAJOR = 4;
constexpr int SCION_GL_VERSION_MINOR = 5;

/*
 * @brief Logs GL_VERSION and GL_RENDERER and checks the context against the required version.
 * Needs a current OpenGL context with the functions already loaded.
 * @param sError receives a readable message when the context is too old.
 * @return Returns true if the context is at least SCION_GL_VERSION_MAJOR.SCION_GL_VERSION_MINOR.
 */
bool ValidateGLContext( std::string& sError );

// Message for a context that could not be created at all
std::string GLContextCreationErrorMessage();
} // namespace Scion::Rendering
