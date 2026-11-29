// <GL/gl.h> declares only OpenGL 1.1
// declares the 2.0 calls used here 
#define GL_GLEXT_PROTOTYPES
#include "quakedef.h"

// zero turns off waterwarp, 1 is on
cvar_t r_waterwarp = {"r_waterwarp", "1"};
// how far each strip of screen slides sideways
// 0.0094 is about 6 pixels on 320px, same as software render
static cvar_t r_waterwarp_amp = {"r_waterwarp_amp", "0.0094"};
// 2.5 waves same as software renderer, 320/128
static cvar_t r_waterwarp_cycles = {"r_waterwarp_cycles", "2.5"};
// waves a second is 0.156 or 20/128, same as software quake
static cvar_t r_waterwarp_speed = {"r_waterwarp_speed", "0.156"};

// vertex shader
static const char *warp_vertex_shader =
    "#version 330 compatibility\n"
    "\n"
    "out vec2 vST;  // vST, where pixel sits on screen from 0 to 1\n"
    "\n"
    "void main ()\n"
    "{\n"
    "   vST = gl_Vertex.xy * .5 + .5; // corners -1 to 1 -> screen position 0 -> 1\n"
    "   gl_Position = gl_Vertex; // already in clip space, no matrix needed\n"
    "}\n";

// fragment shader
static const char *warp_fragment_shader =
    "#version 330 compatibility\n"
    "\n"
    "uniform sampler2D uScene; // left unset: defaults to 0 which this port uses\n"
    "uniform float uPhase; // waves since time 0\n"
    "uniform float uAmp; // half biggest slide in view widths\n"
    "uniform float uCycles; // waves across view\n"
    "\n"
    "in vec2 vST;\n"
    "\n"
    "const float TWOPI = 6.28318530718; // 2 * pi\n"
    "\n"
    "void main ()\n"
    "{  // p = position in view widths, waves same length both ways\n"
    "   vec2 size = vec2 (textureSize (uScene, 0));\n"
    "   size /= size.x;\n"
    "   vec2 p = vST * size;\n"
    "   // rows slide by height, columns by width, 0 to 2*uAmp (D_WarpScreen, d_scan.c)\n"
    "   vec2 slide;\n"
    "   slide.s = uAmp * (1.0 + sin (TWOPI * (p.t * uCycles + uPhase)));\n"
    "   slide.t = uAmp * (1.0 + sin (TWOPI * (p.s * uCycles + uPhase)));\n"
    "   // + 2*uAmp keeps biggest slide inside picture\n"
    "   gl_FragColor = texture (uScene, (p + slide) / (size + 2.*uAmp));\n"
    "}\n";

// sets to 0 when failed
static GLuint warp_program;
static int warp_texture;

// compiles one shader and attaches, errors printed
static void AddShader (GLenum type, const char *source)
{
    GLuint shader = glCreateShader (type);
    GLint ok;
    char log[1024];

    glShaderSource (shader, 1, &source, NULL);
    glCompileShader (shader);
    glGetShaderiv (shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        glGetShaderInfoLog (shader, sizeof(log), NULL, log);
        Con_Printf ("water warp: the %s shader didn't compile:\n%s\n",
            type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
    }
    // attach even if failed, link check below catches
    glAttachShader (warp_program, shader);
    // OpenGL keeps until detached from program anyway
    glDeleteShader (shader);
}

// at startup when OpenGL is ready
// settings, texture, shader program
void R_InitWaterWarp (void)
{
    GLint ok;
    char log[1024];

    Cvar_RegisterVariable (&r_waterwarp);
    Cvar_RegisterVariable (&r_waterwarp_amp);
    Cvar_RegisterVariable (&r_waterwarp_cycles);
    Cvar_RegisterVariable (&r_waterwarp_speed);

    // Quake numbers and binds its own textures, not glGenTextures/glBindTexture
    warp_texture = texture_extension_number++;
    GL_Bind (warp_texture);

    // MIN_FILTER required, default needs mipmaps
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // don't blend pixels from opposite edge
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    warp_program = glCreateProgram ();
    AddShader (GL_VERTEX_SHADER, warp_vertex_shader);
    AddShader (GL_FRAGMENT_SHADER, warp_fragment_shader);
    glLinkProgram (warp_program);
    glGetProgramiv (warp_program, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        glGetProgramInfoLog (warp_program, sizeof(log), NULL, log);
        Con_Printf ("water warp: the shaders did not link:\n%s\n", log);
        // 0 = warp off
        warp_program = 0;
    }
}

// last step of 3D view each frame, HUD is drawn after
void R_WaterWarp (void)
{
    // x, y, width, height
    GLint vp[4];

    // > water means empty or solid not liquid
    // bspfile.h code are negative
    if (!r_waterwarp.value || !warp_program
        || r_viewleaf->contents > CONTENTS_WATER)
        return;
    
    // current viewport set by R_SetupGL, the 3D view
    glGetIntegerv (GL_VIEWPORT, vp);
    // copy view from window, RGB passes alpha test (no alpha)
    GL_Bind (warp_texture);
    glCopyTexImage2D (GL_TEXTURE_2D, 0, GL_RGB, vp[0], vp[1], vp[2], vp[3], 0);

    // scene's depths are still in buffer
    glDisable (GL_DEPTH_TEST);
    // Quake culls front faces and this rectangle is one
    // GL_Set2D and R_SetupGL set both again
    glDisable (GL_CULL_FACE);

    glUseProgram (warp_program);
    glUniform1f (glGetUniformLocation (warp_program, "uAmp"),
        r_waterwarp_amp.value);
    glUniform1f (glGetUniformLocation (warp_program, "uCycles"),
        r_waterwarp_cycles.value);
    // waves gone by = waves per second * game clock (cl.time, same as software Quake)
    glUniform1f (glGetUniformLocation (warp_program, "uPhase"),
        r_waterwarp_speed.value * cl.time);
    // fills viewport, still just the 3D view
    glRectf (-1, -1, 1, 1);
    glUseProgram (0);
}
