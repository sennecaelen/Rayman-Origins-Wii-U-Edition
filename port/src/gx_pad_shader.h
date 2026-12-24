// The shader of the GamePad's own screen (gx_pad.h): a picture times a colour. Included by gx_render.c.
static const char kPadVS[] =
   "#version 420 core\n"
   "layout(location = 0) in vec4 aPos;\n"
   "layout(location = 1) in vec4 aCol;\n"
   "layout(location = 0) out vec2 vUV;\n"
   "layout(location = 1) out vec4 vCol;\n"
   "void main() { gl_Position = vec4(aPos.xy, 0.0, 1.0); vUV = aPos.zw; vCol = aCol; }\n";
static const char kPadPS[] =
   "#version 420 core\n"
   "layout(location = 0) in vec2 vUV;\n"
   "layout(location = 1) in vec4 vCol;\n"
   "layout(location = 0) out vec4 fragColor;\n"
   "layout(binding = 0) uniform sampler2D uPad;\n"
   "void main() { fragColor = texture(uPad, vUV) * vCol; }\n";

static WHBGfxShaderGroup sPad;
static int sHavePad;
