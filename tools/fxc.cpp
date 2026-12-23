// fxc file.hlsl entry profile output [DEFINE…]: compiles a shader for Direct3D 11 with d3dcompiler_47.dll. Used by build_shaders.py.
#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    HMODULE lib = LoadLibraryA("d3dcompiler_47.dll");
    auto compile = lib ? (decltype(&D3DCompileFromFile))(void*)GetProcAddress(lib, "D3DCompileFromFile") : nullptr;
    if (!compile) { puts("d3dcompiler_47.dll is missing"); return 1; }
    std::vector<D3D_SHADER_MACRO> m;
    for (int i = 5; i < argc; i++) m.push_back({argv[i], "1"});
    m.push_back({nullptr, nullptr});
    wchar_t file[MAX_PATH];
    MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, file, MAX_PATH);
    ID3DBlob *code = nullptr, *text = nullptr;
    const HRESULT r = compile(file, m.data(), D3D_COMPILE_STANDARD_FILE_INCLUDE, argv[2], argv[3], D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &text);
    if (FAILED(r)) { printf("%s\n", text ? (const char*)text->GetBufferPointer() : "failed"); return 1; }
    FILE* f = fopen(argv[4], "wb");
    if (!f) return 1;
    fwrite(code->GetBufferPointer(), 1, code->GetBufferSize(), f);
    return fclose(f);
}
