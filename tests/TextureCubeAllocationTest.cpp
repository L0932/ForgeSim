#include <ForgeSim/Renderer/OpenGL/TextureCube.hpp>
#include <ForgeSim/Renderer/OpenGL/Texture2D.hpp>
#include <array>
#include <vector>
#include <glad/gl.h>
#include <iostream>
#include <stdexcept>

using ForgeSim::Renderer::OpenGL::TextureCube;
namespace
{
    GLint limit = 2048;
    GLint storageWidth = 0;
    bool failStorage = false;
    unsigned created = 0, deleted = 0;
    void GLAD_API_PTR GetInteger(GLenum, GLint* value) { *value = limit; }
    void GLAD_API_PTR Create(GLenum, GLsizei, GLuint* handle) { *handle = ++created; }
    void GLAD_API_PTR Storage(GLuint, GLsizei, GLenum, GLsizei width, GLsizei) { storageWidth = failStorage ? 0 : width; }
    void GLAD_API_PTR Level(GLuint, GLint, GLenum, GLint* value) { *value = storageWidth; }
    void GLAD_API_PTR Parameter(GLuint, GLenum, GLint) {}
    void GLAD_API_PTR Delete(GLsizei count, const GLuint*) { deleted += static_cast<unsigned>(count); }
    void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
    template<class F> void Reject(F action)
    {
        bool rejected = false;
        try { action(); } catch (const std::exception&) { rejected = true; }
        Require(rejected, "Expected cubemap allocation rejection.");
    }
}
int main()
{
    glad_glGetIntegerv = GetInteger;
    glad_glCreateTextures = Create;
    glad_glTextureStorage2D = Storage;
    glad_glGetTextureLevelParameteriv = Level;
    glad_glTextureParameteri = Parameter;
    glad_glDeleteTextures = Delete;
    try
    {
        {
            TextureCube active{512, 10};
            const auto originalCreated = created;
            Reject([] { TextureCube oversized{4096, 13}; });
            Require(created == originalCreated && deleted == 0 && active.Size() == 512,
                "Unsupported size changed existing cubemap or allocated a handle.");
            failStorage = true;
            Reject([] { TextureCube failed{1024, 11}; });
            Require(created == originalCreated + 1 && deleted == 1 && active.Size() == 512,
                "Failed allocation leaked a handle or changed existing cubemap.");
            const std::array<float, 12> hdrPixels{};
            Reject([&] { ForgeSim::Renderer::OpenGL::Texture2D hdr{2, 2, hdrPixels}; });
            Require(deleted == 2, "Failed HDR storage leaked a texture handle.");
            const std::vector<float> oversizedHdr(4096 * 3);
            const auto beforeOversized = created;
            Reject([&] { ForgeSim::Renderer::OpenGL::Texture2D hdr{4096, 1, oversizedHdr}; });
            Require(created == beforeOversized, "Unsupported HDR dimensions allocated a texture handle.");
            failStorage = false;
            { TextureCube replacement{2048, 12}; }
            Require(deleted == 3, "Successful temporary allocation was not released.");
        }
        Require(deleted == created, "Cubemap handles leaked.");
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
