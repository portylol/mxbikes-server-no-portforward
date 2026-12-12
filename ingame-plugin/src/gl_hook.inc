// ================================================================ Dear ImGui inside MX Bikes
// MX Bikes draws with OpenGL (a 4.6 compatibility context) and calls gdi32!SwapBuffers from mxbikes.exe once a frame.
// We patch that import (like sendto/recvfrom) and draw the ImGui frame on top just before the game's own swap.
// If the hook never runs (another renderer, a launcher, MXB_NO_IMGUI=1, or player.ini [ui] renderer=classic),
// the plugin keeps drawing its classic menu through the game's plugin Draw() call.

// ---- GL bits the legacy backend doesn't save: shaders, buffers, VAO, framebuffer, sampler
#define MXB_GL_CURRENT_PROGRAM 0x8B8D
#define MXB_GL_ARRAY_BUFFER 0x8892
#define MXB_GL_ARRAY_BUFFER_BINDING 0x8894
#define MXB_GL_ELEMENT_ARRAY_BUFFER 0x8893
#define MXB_GL_ELEMENT_ARRAY_BUFFER_BINDING 0x8895
#define MXB_GL_PIXEL_UNPACK_BUFFER 0x88EC
#define MXB_GL_PIXEL_UNPACK_BUFFER_BINDING 0x88EF
#define MXB_GL_VERTEX_ARRAY_BINDING 0x85B5
#define MXB_GL_DRAW_FRAMEBUFFER 0x8CA9
#define MXB_GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define MXB_GL_ACTIVE_TEXTURE 0x84E0
#define MXB_GL_CLIENT_ACTIVE_TEXTURE 0x84E1
#define MXB_GL_TEXTURE0 0x84C0
#define MXB_GL_SAMPLER_BINDING 0x8919
#define MXB_GL_FRAMEBUFFER_SRGB 0x8DB9
typedef void (APIENTRY* PFN_UseProgram)(GLuint);
typedef void (APIENTRY* PFN_BindBuffer)(GLenum, GLuint);
typedef void (APIENTRY* PFN_BindVertexArray)(GLuint);
typedef void (APIENTRY* PFN_BindFramebuffer)(GLenum, GLuint);
typedef void (APIENTRY* PFN_BindSampler)(GLuint, GLuint);
typedef void (APIENTRY* PFN_ActiveTexture)(GLenum);
typedef void (APIENTRY* PFN_VertexAttribArray)(GLuint);
typedef void (APIENTRY* PFN_GetVertexAttribiv)(GLuint, GLenum, GLint*);
#define MXB_GL_VERTEX_ATTRIB_ARRAY_ENABLED 0x8622
#define MXB_GL_TEXTURE_3D 0x806F
#define MXB_GL_TEXTURE_CUBE_MAP 0x8513
#define MXB_GL_TEXTURE_RECTANGLE 0x84F5
struct GlExt {
    bool loaded = false;
    PFN_UseProgram useProgram = nullptr; PFN_BindBuffer bindBuffer = nullptr; PFN_BindVertexArray bindVertexArray = nullptr;
    PFN_BindFramebuffer bindFramebuffer = nullptr; PFN_BindSampler bindSampler = nullptr;
    PFN_ActiveTexture activeTexture = nullptr, clientActiveTexture = nullptr;
    PFN_VertexAttribArray enableAttrib = nullptr, disableAttrib = nullptr; PFN_GetVertexAttribiv getAttrib = nullptr;
} g_gl;

void LoadGlExt() {
    auto get = [](const char* n) -> void* { void* p = (void*)wglGetProcAddress(n); return (p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1) ? nullptr : p; };
    g_gl.useProgram = (PFN_UseProgram)get("glUseProgram");
    g_gl.bindBuffer = (PFN_BindBuffer)get("glBindBuffer");
    g_gl.bindVertexArray = (PFN_BindVertexArray)get("glBindVertexArray");
    g_gl.bindFramebuffer = (PFN_BindFramebuffer)get("glBindFramebuffer");
    g_gl.bindSampler = (PFN_BindSampler)get("glBindSampler");
    g_gl.activeTexture = (PFN_ActiveTexture)get("glActiveTexture");
    g_gl.clientActiveTexture = (PFN_ActiveTexture)get("glClientActiveTexture");
    g_gl.enableAttrib = (PFN_VertexAttribArray)get("glEnableVertexAttribArray");
    g_gl.disableAttrib = (PFN_VertexAttribArray)get("glDisableVertexAttribArray");
    g_gl.getAttrib = (PFN_GetVertexAttribiv)get("glGetVertexAttribiv");
    g_gl.loaded = true;
}

struct GlSaved { GLint program = 0, array = 0, element = 0, unpack = 0, vao = 0, fbo = 0, active = 0, clientActive = 0, sampler = 0; GLboolean srgb = 0; unsigned attribs = 0; };
GlSaved SaveGl() {
    GlSaved s;
    glGetIntegerv(MXB_GL_ACTIVE_TEXTURE, &s.active);
    glGetIntegerv(MXB_GL_CLIENT_ACTIVE_TEXTURE, &s.clientActive);
    if (g_gl.activeTexture) g_gl.activeTexture(MXB_GL_TEXTURE0);
    if (g_gl.clientActiveTexture) g_gl.clientActiveTexture(MXB_GL_TEXTURE0);
    if (g_gl.useProgram) { glGetIntegerv(MXB_GL_CURRENT_PROGRAM, &s.program); g_gl.useProgram(0); }
    if (g_gl.bindVertexArray) { glGetIntegerv(MXB_GL_VERTEX_ARRAY_BINDING, &s.vao); g_gl.bindVertexArray(0); }
    if (g_gl.bindBuffer) {
        glGetIntegerv(MXB_GL_ARRAY_BUFFER_BINDING, &s.array); glGetIntegerv(MXB_GL_ELEMENT_ARRAY_BUFFER_BINDING, &s.element); glGetIntegerv(MXB_GL_PIXEL_UNPACK_BUFFER_BINDING, &s.unpack);
        g_gl.bindBuffer(MXB_GL_ARRAY_BUFFER, 0); g_gl.bindBuffer(MXB_GL_ELEMENT_ARRAY_BUFFER, 0); g_gl.bindBuffer(MXB_GL_PIXEL_UNPACK_BUFFER, 0);
    }
    if (g_gl.bindFramebuffer) { glGetIntegerv(MXB_GL_DRAW_FRAMEBUFFER_BINDING, &s.fbo); g_gl.bindFramebuffer(MXB_GL_DRAW_FRAMEBUFFER, 0); }
    if (g_gl.bindSampler) { glGetIntegerv(MXB_GL_SAMPLER_BINDING, &s.sampler); g_gl.bindSampler(0, 0); }
    // generic attribute arrays left on in the default VAO would take over from the fixed-function vertex array
    if (g_gl.getAttrib && g_gl.disableAttrib)
        for (GLuint i = 0; i < 8; i++) { GLint on = 0; g_gl.getAttrib(i, MXB_GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on); if (on) { s.attribs |= 1u << i; g_gl.disableAttrib(i); } }
    s.srgb = glIsEnabled(MXB_GL_FRAMEBUFFER_SRGB);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glDisable(MXB_GL_FRAMEBUFFER_SRGB); glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glDisable(GL_TEXTURE_GEN_S); glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_1D); glDisable(MXB_GL_TEXTURE_3D); glDisable(MXB_GL_TEXTURE_CUBE_MAP); glDisable(MXB_GL_TEXTURE_RECTANGLE);
    glDisable(GL_CLIP_PLANE0); glDisable(GL_CLIP_PLANE1); glDisable(GL_POLYGON_STIPPLE); glDisable(GL_LINE_SMOOTH);
    glDrawBuffer(GL_BACK);
    glMatrixMode(GL_TEXTURE); glPushMatrix(); glLoadIdentity();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    return s;
}
void RestoreGl(const GlSaved& s) {
    glMatrixMode(GL_TEXTURE); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
    glPopClientAttrib();
    glPopAttrib();
    if (s.srgb) glEnable(MXB_GL_FRAMEBUFFER_SRGB);
    if (g_gl.bindSampler) g_gl.bindSampler(0, (GLuint)s.sampler);
    if (g_gl.bindFramebuffer) g_gl.bindFramebuffer(MXB_GL_DRAW_FRAMEBUFFER, (GLuint)s.fbo);
    if (g_gl.bindBuffer) { g_gl.bindBuffer(MXB_GL_PIXEL_UNPACK_BUFFER, (GLuint)s.unpack); g_gl.bindBuffer(MXB_GL_ARRAY_BUFFER, (GLuint)s.array); }
    if (g_gl.enableAttrib) for (GLuint i = 0; i < 8; i++) if (s.attribs & (1u << i)) g_gl.enableAttrib(i);   // still the default VAO here
    if (g_gl.bindVertexArray) g_gl.bindVertexArray((GLuint)s.vao);
    if (g_gl.bindBuffer) g_gl.bindBuffer(MXB_GL_ELEMENT_ARRAY_BUFFER, (GLuint)s.element);   // after the VAO: it belongs to it
    if (g_gl.useProgram) g_gl.useProgram((GLuint)s.program);
    if (g_gl.clientActiveTexture) g_gl.clientActiveTexture((GLenum)s.clientActive);
    if (g_gl.activeTexture) g_gl.activeTexture((GLenum)s.active);
}

// ---- the hook
typedef BOOL(WINAPI* SwapBuffersFn)(HDC);
SwapBuffersFn g_realSwap = nullptr;
void** g_swapSlot = nullptr;
std::atomic<DWORD> g_guiFrameAt{0};          // last frame ImGui drew (Draw() leaves the classic UI out while it's recent)
std::atomic<bool> g_guiBroken{false};        // something went wrong: classic UI from now on
bool g_guiWanted = true;

void** ImportSlotIn(const char* dll, const char* name) {
    BYTE* base = (BYTE*)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto imp = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((const char*)(base + imp->Name), dll) != 0) continue;
        auto names = (IMAGE_THUNK_DATA*)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto slots = (IMAGE_THUNK_DATA*)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, name) == 0) return (void**)&slots->u1.Function;
        }
    }
    return nullptr;
}

void GuiOnSwap(HDC dc);   // ui_hud.inc

BOOL WINAPI HookSwapBuffers(HDC dc) {
    if (!g_guiBroken) {
        try { GuiOnSwap(dc); }
        catch (...) { g_guiBroken = true; Log("ImGui: error while drawing, back to the classic menu"); }
    }
    return g_realSwap ? g_realSwap(dc) : FALSE;
}

void HookSwap() {
    wchar_t off[8]{};
    if (GetEnvironmentVariableW(L"MXB_NO_IMGUI", off, 8)) { g_guiWanted = false; Log("ImGui: off (MXB_NO_IMGUI)"); return; }
    if (_wcsicmp(IniGet(PlayerIni(), L"ui", L"renderer", L"imgui").c_str(), L"classic") == 0) { g_guiWanted = false; Log("ImGui: off (player.ini [ui] renderer=classic)"); return; }
    void** slot = ImportSlotIn("gdi32.dll", "SwapBuffers");
    if (slot && Patch(slot, (void*)&HookSwapBuffers, (void**)&g_realSwap)) g_swapSlot = slot;
    Log("ImGui: SwapBuffers %s", g_swapSlot ? "hooked" : "NOT found (classic menu)");
}

void UnhookSwap() {
    if (g_swapSlot && g_realSwap) Patch(g_swapSlot, (void*)g_realSwap, nullptr);
    g_swapSlot = nullptr;
}

// ImGui draws this frame: the plugin's classic Draw() output stays empty
bool GuiOwnsScreen() { return g_guiWanted && !g_guiBroken && g_swapSlot && GetTickCount() - g_guiFrameAt < 400; }
