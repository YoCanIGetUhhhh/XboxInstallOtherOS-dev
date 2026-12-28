# The two places of Microsoft's converter that only their own compiler takes.  Usage: fix.py <folder ShaderConverter>
import sys
d = sys.argv[1]
def one(f, a, b):
    p = d + "/ShaderConv/" + f; s = open(p, encoding="utf-8-sig").read(); assert s.count(a) >= 1, (f, a); open(p, "w", encoding="utf-8", newline="\n").write(s.replace(a, b, 1))
one("psconv.cpp", "    DWORD* pdwCurInstr = pdwInstrs;\n", "    DWORD* pdwCurInstr; pdwCurInstr = pdwInstrs;\n")
one("psconv.cpp", "    const DWORD* pdwCurToken = pdwCodeBytes + 1;\n", "    const DWORD* pdwCurToken; pdwCurToken = pdwCodeBytes + 1;\n")
one("context.cpp", "max( srcOperand.m_Valuef[i], -1.0f )", "x9_max( srcOperand.m_Valuef[i], -1.0f )")
one("context.cpp", "min( srcOperand.m_Valuef[i], 1.0f )", "x9_min( srcOperand.m_Valuef[i], 1.0f )")
p = d + "/Inc/ShaderConv.h"; s = open(p, encoding="utf-8-sig").read(); a = "#define Check(a) {if(!(a)) {DebugBreak();}}"; assert a in s
open(p, "w", encoding="utf-8", newline="\n").write(s.replace(a, "#define Check(a) {if(!(a)) {x9_bad(__FILE__, __LINE__);}}"))
# The comparison with a depth texture looked at the wrong register: the numbers there are those of the old program, src0 has the new ones
one("context.cpp", "        if ((m_inputRegs.v[src0.RegIndex()].WriteMask() & D3D10_SB_COMPONENT_MASK_Z) == 0)\n", "        bool haveZ = false; for (const InputRegister &r : m_inputRegs.v) if (r.GetType() == InputRegister::Input && r.Reg() == src0.RegIndex() && (r.WriteMask() & D3D10_SB_COMPONENT_MASK_Z)) haveZ = true;\n        if (!haveZ)\n")
# One number for all four components, written four times as other compilers do it
p = d + "/Inc/ShaderBinary.h"; s = open(p, encoding="utf-8-sig").read()
for t, f in (("int", "m_Value"), ("float", "m_Valuef")):
    a = """    COperand(%s Imm32): COperandBase()
    {
        m_Modifier = D3D10_SB_OPERAND_MODIFIER_NONE;
        m_WriteMask = 0;
        m_Type = D3D10_SB_OPERAND_TYPE_IMMEDIATE32;
        m_bExtendedOperand = FALSE;
        m_IndexDimension = D3D10_SB_OPERAND_INDEX_0D;
        %s[0] = Imm32;
        m_NumComponents = D3D10_SB_OPERAND_1_COMPONENT;
    }
""" % (t, f)
    assert s.count(a) == 1
    s = s.replace(a, """    COperand(%s Imm32): COperandBase()
    {
        m_Modifier = D3D10_SB_OPERAND_MODIFIER_NONE;
        m_ComponentSelection = D3D10_SB_OPERAND_4_COMPONENT_SWIZZLE_MODE;
        m_Swizzle[0] = D3D10_SB_4_COMPONENT_X;
        m_Swizzle[1] = D3D10_SB_4_COMPONENT_Y;
        m_Swizzle[2] = D3D10_SB_4_COMPONENT_Z;
        m_Swizzle[3] = D3D10_SB_4_COMPONENT_W;
        m_Type = D3D10_SB_OPERAND_TYPE_IMMEDIATE32;
        m_bExtendedOperand = FALSE;
        m_NumComponents = D3D10_SB_OPERAND_4_COMPONENT;
        m_IndexDimension = D3D10_SB_OPERAND_INDEX_0D;
        %s[0] = %s[1] = %s[2] = %s[3] = Imm32;
    }
""" % (t, f, f, f, f))
open(p, "w", encoding="utf-8", newline="\n").write(s)
# vs_1_x: "mov a0.x" rounds down, only "mova" goes to the nearest number
p = d + "/ShaderConv/context.cpp"; s = open(p, encoding="utf-8-sig").read(); i = s.index("CContext::Translate_MOV("); j = s.index("D3D10_SB_OPCODE_ROUND_NE", i); assert j - i < 900
open(p, "w", encoding="utf-8", newline="\n").write(s[:j] + "D3D10_SB_OPCODE_ROUND_NI" + s[j + len("D3D10_SB_OPCODE_ROUND_NE"):])
# Places on the screen with 1/w = 0 (programs that draw only flat pictures): as if it were 1
one("tlvsconv.cpp", """                    D3D11_SB_OPCODE_RCP,
                    CTempOperandDst( SREG_TMP2, D3D10_SB_OPERAND_4_COMPONENT_MASK_X ),
                    CSwizzle( CInputOperand4(0), __SWIZZLE_W )));
""", """                    D3D10_SB_OPCODE_MOVC,
                    CTempOperandDst( SREG_TMP2, D3D10_SB_OPERAND_4_COMPONENT_MASK_X ),
                    CSwizzle( CInputOperand4(0), __SWIZZLE_W ),
                    CSwizzle( CInputOperand4(0), __SWIZZLE_W ),
                    COperand( 1.0f ) ));
            m_pShaderAsm->EmitInstruction(
                CInstruction(
                    D3D11_SB_OPCODE_RCP,
                    CTempOperandDst( SREG_TMP2, D3D10_SB_OPERAND_4_COMPONENT_MASK_X ),
                    CSwizzle( CTempOperand4( SREG_TMP2 ), __SWIZZLE_X )));
""")
# A colour that the vertex program does not write is white for the older pixel programs
one("psconv.cpp", "    InitializeTempRegistersForUndeclaredInputs(m_inputDecls, uiTotalTempRegs);\n", """    InitializeTempRegistersForUndeclaredInputs(m_inputDecls, uiTotalTempRegs);
    if ( m_version < D3DPS_VERSION(3, 0) )
        for ( UINT i = 0, n = m_inputDecls.GetSize(); i < n; ++i )
            if ( m_inputDecls[i].Usage == D3DDECLUSAGE_COLOR && m_inputDecls[i].UsageIndex == 0 && m_inputRegs.v[m_inputDecls[i].RegIndex].GetType() == InputRegister::Undeclared )
                m_pShaderAsm->EmitInstruction( CInstruction( D3D10_SB_OPCODE_MOV, CTempOperandDst( m_defaultInputRegs[m_inputDecls[i].RegIndex] ), COperand( 1.0f ) ) );
""")
# With point sprites all coordinates are those of the sprite, also for the fixed functions (their program is a ps_2_0 here)
one("psconv.cpp", "((m_version < D3DPS_VERSION(2,0)) ", "((m_version < D3DPS_VERSION(2,0) || x9_fixed) ")
one("psconv.cpp", "namespace ShaderConv\n{", "extern bool x9_fixed;\nnamespace ShaderConv\n{")
