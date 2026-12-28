/* Of this header of the Windows Driver Kit the shader converter needs only the numbers of the shader programs */
#pragma once
#undef D3D12_TOKENIZED_PROGRAM_FORMAT_HEADER
#include "D3D12TokenizedProgramFormat.hpp"
typedef enum { D3D10DDIRESOURCE_BUFFER = 1, D3D10DDIRESOURCE_TEXTURE1D, D3D10DDIRESOURCE_TEXTURE2D, D3D10DDIRESOURCE_TEXTURE3D, D3D10DDIRESOURCE_TEXTURECUBE } D3D10DDIRESOURCE_TYPE;
