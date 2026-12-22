#include "shadergen.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

ShaderGen::ShaderGen(HostDisplay::RenderAPI render_api, bool supports_dual_source_blend)
  : m_render_api(render_api), m_supports_dual_source_blend(supports_dual_source_blend)
{
}

ShaderGen::~ShaderGen() = default;

void ShaderGen::DefineMacro(std::stringstream& ss, const char* name, bool enabled)
{
  ss << "#define " << name << " " << static_cast<uint32_t>(enabled) << "\n";
}

void ShaderGen::WriteHeader(std::stringstream& ss)
{
  ss << "#version 450 core\n\n";

  DefineMacro(ss, "API_OPENGL", false);
  DefineMacro(ss, "API_OPENGL_ES", false);
  DefineMacro(ss, "API_D3D11", false);
  DefineMacro(ss, "API_D3D12", false);
  DefineMacro(ss, "API_VULKAN", true);

  ss << "#define GLSL 1\n";
  ss << "#define float2 vec2\n";
  ss << "#define float3 vec3\n";
  ss << "#define float4 vec4\n";
  ss << "#define int2 ivec2\n";
  ss << "#define int3 ivec3\n";
  ss << "#define int4 ivec4\n";
  ss << "#define uint2 uvec2\n";
  ss << "#define uint3 uvec3\n";
  ss << "#define uint4 uvec4\n";
  ss << "#define float2x2 mat2\n";
  ss << "#define float3x3 mat3\n";
  ss << "#define float4x4 mat4\n";
  ss << "#define mul(x, y) ((x) * (y))\n";
  ss << "#define nointerpolation flat\n";
  ss << "#define frac fract\n";
  ss << "#define lerp mix\n";

  ss << "#define CONSTANT const\n";
  ss << "#define GLOBAL\n";
  ss << "#define FOR_UNROLL for\n";
  ss << "#define FOR_LOOP for\n";
  ss << "#define IF_BRANCH if\n";
  ss << "#define IF_FLATTEN if\n";
  ss << "#define VECTOR_EQ(a, b) ((a) == (b))\n";
  ss << "#define VECTOR_NEQ(a, b) ((a) != (b))\n";
  ss << "#define VECTOR_COMP_EQ(a, b) equal((a), (b))\n";
  ss << "#define VECTOR_COMP_NEQ(a, b) notEqual((a), (b))\n";
  ss << "#define SAMPLE_TEXTURE(name, coords) texture(name, coords)\n";
  ss << "#define SAMPLE_TEXTURE_OFFSET(name, coords, offset) textureOffset(name, coords, offset)\n";
  ss << "#define SAMPLE_TEXTURE_LEVEL(name, coords, level) textureLod(name, coords, level)\n";
  ss << "#define SAMPLE_TEXTURE_LEVEL_OFFSET(name, coords, level, offset) textureLod(name, coords, level, offset)\n";
  ss << "#define LOAD_TEXTURE(name, coords, mip) texelFetch(name, coords, mip)\n";
  ss << "#define LOAD_TEXTURE_MS(name, coords, sample) texelFetch(name, coords, int(sample))\n";
  ss << "#define LOAD_TEXTURE_OFFSET(name, coords, mip, offset) texelFetchOffset(name, coords, mip, offset)\n";
  ss << "#define LOAD_TEXTURE_BUFFER(name, index) texelFetch(name, index)\n";
  ss << "#define BEGIN_ARRAY(type, size) type[size](\n";
  ss << "#define END_ARRAY )\n";

  ss << "float saturate(float value) { return clamp(value, 0.0, 1.0); }\n";
  ss << "float2 saturate(float2 value) { return clamp(value, float2(0.0, 0.0), float2(1.0, 1.0)); }\n";
  ss << "float3 saturate(float3 value) { return clamp(value, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0)); }\n";
  ss << "float4 saturate(float4 value) { return clamp(value, float4(0.0, 0.0, 0.0, 0.0), float4(1.0, 1.0, 1.0, "
        "1.0)); }\n";

  ss << "\n";
}

void ShaderGen::WriteUniformBufferDeclaration(std::stringstream& ss, bool push_constant_on_vulkan)
{
  if (push_constant_on_vulkan)
    ss << "layout(push_constant) uniform PushConstants\n";
  else
    ss << "layout(std140, set = 0, binding = 0) uniform UBOBlock\n";
}

void ShaderGen::DeclareUniformBuffer(std::stringstream& ss, const std::initializer_list<const char*>& members,
                                     bool push_constant_on_vulkan)
{
  WriteUniformBufferDeclaration(ss, push_constant_on_vulkan);

  ss << "{\n";
  for (const char* member : members)
    ss << member << ";\n";
  ss << "};\n\n";
}

void ShaderGen::DeclareTexture(std::stringstream& ss, const char* name, uint32_t index, bool multisampled /* = false */)
{
  ss << "layout(set = 0, binding = " << (index + 1u) << ") ";

  ss << "uniform " << (multisampled ? "sampler2DMS " : "sampler2D ") << name << ";\n";
}

void ShaderGen::DeclareTextureBuffer(std::stringstream& ss, const char* name, uint32_t index, bool is_int, bool is_unsigned)
{
  ss << "layout(set = 0, binding = " << index << ") ";

  ss << "uniform " << (is_int ? (is_unsigned ? "u" : "i") : "") << "samplerBuffer " << name << ";\n";
}

const char* ShaderGen::GetInterpolationQualifier(bool interface_block, bool centroid_interpolation,
                                                 bool sample_interpolation, bool is_out) const
{
  return (sample_interpolation ? "sample " : (centroid_interpolation ? "centroid " : ""));
}

void ShaderGen::DeclareVertexEntryPoint(
  std::stringstream& ss, const std::initializer_list<const char*>& attributes, uint32_t num_color_outputs,
  uint32_t num_texcoord_outputs, const std::initializer_list<std::pair<const char*, const char*>>& additional_outputs,
  bool declare_vertex_id /* = false */, const char* output_block_suffix /* = "" */, bool msaa /* = false */,
  bool ssaa /* = false */, bool noperspective_color /* = false */)
{
  uint32_t attribute_counter = 0;
  for (const char* attribute : attributes)
  {
    ss << "layout(location = " << attribute_counter << ") in " << attribute << ";\n";
    attribute_counter++;
  }

  const char* qualifier = GetInterpolationQualifier(true, msaa, ssaa, true);

  ss << "layout(location = 0) ";

  ss << "out VertexData" << output_block_suffix << " {\n";
  for (uint32_t i = 0; i < num_color_outputs; i++)
    ss << "  " << (noperspective_color ? "noperspective " : "") << qualifier << "float4 v_col" << i << ";\n";

  for (uint32_t i = 0; i < num_texcoord_outputs; i++)
    ss << "  " << qualifier << "float2 v_tex" << i << ";\n";

  for (const auto& [qualifiers, name] : additional_outputs)
  {
    const char* qualifier_to_use = (qualifiers && qualifiers[0] != '\0') ? qualifiers : qualifier;
    ss << "  " << qualifier_to_use << " " << name << ";\n";
  }
  ss << "};\n";

  ss << "#define v_pos gl_Position\n\n";
  if (declare_vertex_id)
  {
    ss << "#define v_id uint(gl_VertexIndex)\n";
  }

  ss << "\n";
  ss << "void main()\n";
}

void ShaderGen::DeclareFragmentEntryPoint(
  std::stringstream& ss, uint32_t num_color_inputs, uint32_t num_texcoord_inputs,
  const std::initializer_list<std::pair<const char*, const char*>>& additional_inputs,
  bool declare_fragcoord /* = false */, uint32_t num_color_outputs /* = 1 */, bool depth_output /* = false */,
  bool msaa /* = false */, bool ssaa /* = false */, bool declare_sample_id /* = false */,
  bool noperspective_color /* = false */)
{
  const char* qualifier = GetInterpolationQualifier(true, msaa, ssaa, false);

  ss << "layout(location = 0) ";

  ss << "in VertexData {\n";
  for (uint32_t i = 0; i < num_color_inputs; i++)
    ss << "  " << qualifier << (noperspective_color ? "noperspective " : "") << "float4 v_col" << i << ";\n";

  for (uint32_t i = 0; i < num_texcoord_inputs; i++)
    ss << "  " << qualifier << "float2 v_tex" << i << ";\n";

  for (const auto& [qualifiers, name] : additional_inputs)
  {
    const char* qualifier_to_use = (qualifiers && qualifiers[0] != '\0') ? qualifiers : qualifier;
    ss << "  " << qualifier_to_use << " " << name << ";\n";
  }
  ss << "};\n";

  if (declare_fragcoord)
    ss << "#define v_pos gl_FragCoord\n";

  if (declare_sample_id)
    ss << "#define f_sample_index uint(gl_SampleID)\n";

  if (depth_output)
    ss << "#define o_depth gl_FragDepth\n";

  if (m_supports_dual_source_blend)
  {
    for (uint32_t i = 0; i < num_color_outputs; i++)
      ss << "layout(location = 0, index = " << i << ") out float4 o_col" << i << ";\n";
  }
  else
  {
    for (uint32_t i = 0; i < num_color_outputs; i++)
      ss << "layout(location = " << i << ") out float4 o_col" << i << ";\n";
  }

  ss << "\n";

  ss << "void main()\n";
}

std::string ShaderGen::GenerateScreenQuadVertexShader()
{
  std::stringstream ss;
  WriteHeader(ss);
  DeclareVertexEntryPoint(ss, {}, 0, 1, {}, true);
  ss << R"(
{
  v_tex0 = float2(float((v_id << 1) & 2u), float(v_id & 2u));
  v_pos = float4(v_tex0 * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
  #if API_OPENGL || API_OPENGL_ES || API_VULKAN
    v_pos.y = -v_pos.y;
  #endif
}
)";

  return ss.str();
}

std::string ShaderGen::GenerateUVQuadVertexShader()
{
  std::stringstream ss;
  WriteHeader(ss);
  DeclareUniformBuffer(ss, {"float2 u_uv_min", "float2 u_uv_max"}, true);
  DeclareVertexEntryPoint(ss, {}, 0, 1, {}, true);
  ss << R"(
{
  v_tex0 = float2(float((v_id << 1) & 2u), float(v_id & 2u));
  v_pos = float4(v_tex0 * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
  v_tex0 = u_uv_min + (u_uv_max - u_uv_min) * v_tex0;
  #if API_OPENGL || API_OPENGL_ES || API_VULKAN
    v_pos.y = -v_pos.y;
  #endif
}
)";

  return ss.str();
}

std::string ShaderGen::GenerateCopyFragmentShader()
{
  std::stringstream ss;
  WriteHeader(ss);
  DeclareUniformBuffer(ss, {"float4 u_src_rect"}, true);
  DeclareTexture(ss, "samp0", 0);
  DeclareFragmentEntryPoint(ss, 0, 1, {}, false, 1);

  ss << R"(
{
  float2 coords = u_src_rect.xy + v_tex0 * u_src_rect.zw;
  o_col0 = SAMPLE_TEXTURE(samp0, coords);
}
)";

  return ss.str();
}
