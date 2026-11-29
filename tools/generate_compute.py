import sys, subprocess, struct, pathlib, tempfile, shutil, re, json
from dot_research_spirv import assembly as dot_research_asm, nibble_assembly

def dot_asm(bits):
    return f"""OpCapability Shader
OpCapability Int{bits}
OpCapability DotProductKHR
OpCapability DotProductInputAllKHR
OpExtension "SPV_KHR_integer_dot_product"
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %buf
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn LocalInvocationId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %block 0 Offset 0
OpDecorate %block Block
OpDecorate %buf DescriptorSet 0
OpDecorate %buf Binding 0
%void = OpTypeVoid
%ft = OpTypeFunction %void
%uint = OpTypeInt 32 0
%int = OpTypeInt 32 1
%narrow = OpTypeInt {bits} 1
%vec = OpTypeVector %narrow 2
%u3 = OpTypeVector %uint 3
%pin = OpTypePointer Input %u3
%gid = OpVariable %pin Input
%arr = OpTypeRuntimeArray %uint
%block = OpTypeStruct %arr
%pblock = OpTypePointer StorageBuffer %block
%buf = OpVariable %pblock StorageBuffer
%ptr = OpTypePointer StorageBuffer %uint
%zero = OpConstant %uint 0
%sixtyfour = OpConstant %uint 64
%one = OpConstant %narrow 1
%two = OpConstant %narrow 2
%three = OpConstant %narrow 3
%main = OpFunction %void None %ft
%entry = OpLabel
%gidv = OpLoad %u3 %gid
%i = OpCompositeExtract %uint %gidv 0
%idx = OpIAdd %uint %i %sixtyfour
%inputptr = OpAccessChain %ptr %buf %zero %idx
%input = OpLoad %uint %inputptr
%si = OpBitcast %int %input
%a = OpSConvert %narrow %si
%ap = OpIAdd %narrow %a %one
%x = OpCompositeConstruct %vec %a %ap
%y = OpCompositeConstruct %vec %two %three
%dot = OpSDotKHR %int %x %y
%answer = OpBitcast %uint %dot
%outptr = OpAccessChain %ptr %buf %zero %i
OpStore %outptr %answer
OpReturn
OpFunctionEnd
"""


def matrix_asm(kind):
    floating=kind==12
    signed=kind==13
    cap='Float16' if floating else 'Int8'
    types='%narrow = OpTypeFloat 16\n%out = OpTypeFloat 32' if floating else ('%narrow = OpTypeInt 8 1\n%out = OpTypeInt 32 1' if signed else '%narrow = OpTypeInt 8 0')
    out='%out' if floating or signed else '%uint'
    convert='OpFConvert' if floating else ('OpSConvert' if signed else 'OpUConvert')
    signed_flags=' MatrixASignedComponentsKHR|MatrixBSignedComponentsKHR|MatrixCSignedComponentsKHR|MatrixResultSignedComponentsKHR' if signed else ''
    return f"""OpCapability Shader
OpCapability GroupNonUniform
OpCapability {cap}
OpCapability VulkanMemoryModel
OpCapability CooperativeMatrixKHR
OpExtension "SPV_KHR_cooperative_matrix"
OpMemoryModel Logical Vulkan
OpEntryPoint GLCompute %main "main" %sub %buf
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %sub BuiltIn SubgroupId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %block 0 Offset 0
OpDecorate %block Block
OpDecorate %buf DescriptorSet 0
OpDecorate %buf Binding 0
%void = OpTypeVoid
%ft = OpTypeFunction %void
%uint = OpTypeInt 32 0
{types}
%pin = OpTypePointer Input %uint
%sub = OpVariable %pin Input
%arr = OpTypeRuntimeArray {out}
%block = OpTypeStruct %arr
%pblock = OpTypePointer StorageBuffer %block
%buf = OpVariable %pblock StorageBuffer
%ptr = OpTypePointer StorageBuffer {out}
%zero = OpConstant %uint 0
%one = OpConstant %uint 1
%two = OpConstant %uint 2
%scope = OpConstant %uint 3
%dim = OpConstant %uint 16
%tile = OpConstant %uint 256
%inA = OpConstant %uint 512
%inB = OpConstant %uint 513
%c0 = OpConstant {out} 0
%matA = OpTypeCooperativeMatrixKHR %narrow %scope %dim %dim %zero
%matB = OpTypeCooperativeMatrixKHR %narrow %scope %dim %dim %one
%matC = OpTypeCooperativeMatrixKHR {out} %scope %dim %dim %two
%main = OpFunction %void None %ft
%entry = OpLabel
%pa = OpAccessChain %ptr %buf %zero %inA
%pb = OpAccessChain %ptr %buf %zero %inB
%av = OpLoad {out} %pa
%bv = OpLoad {out} %pb
%a = {convert} %narrow %av
%b = {convert} %narrow %bv
%ma = OpCompositeConstruct %matA %a
%mb = OpCompositeConstruct %matB %b
%mc = OpCompositeConstruct %matC %c0
%result = OpCooperativeMatrixMulAddKHR %matC %ma %mb %mc{signed_flags}
%sg = OpLoad %uint %sub
%off = OpIMul %uint %sg %tile
%dest = OpAccessChain %ptr %buf %zero %off
OpCooperativeMatrixStoreKHR %dest %result %zero %dim
OpReturn
OpFunctionEnd
"""


def matrix_lane_asm():
    # Same input/output contract as GLSL TEST=4: uint inputs at 64/65,
    # FP16 A/B, FP32 accumulator, number of mismatching components per lane.
    return """OpCapability Shader
OpCapability GroupNonUniform
OpCapability Float16
OpCapability VulkanMemoryModel
OpCapability CooperativeMatrixKHR
OpExtension "SPV_KHR_cooperative_matrix"
OpMemoryModel Logical Vulkan
OpEntryPoint GLCompute %main "main" %gid %buf
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn LocalInvocationId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %block 0 Offset 0
OpDecorate %block Block
OpDecorate %buf DescriptorSet 0
OpDecorate %buf Binding 0
%void = OpTypeVoid
%ft = OpTypeFunction %void
%bool = OpTypeBool
%uint = OpTypeInt 32 0
%half = OpTypeFloat 16
%float = OpTypeFloat 32
%u3 = OpTypeVector %uint 3
%pin = OpTypePointer Input %u3
%gid = OpVariable %pin Input
%arr = OpTypeRuntimeArray %uint
%block = OpTypeStruct %arr
%pblock = OpTypePointer StorageBuffer %block
%buf = OpVariable %pblock StorageBuffer
%ptr = OpTypePointer StorageBuffer %uint
%zero = OpConstant %uint 0
%one = OpConstant %uint 1
%two = OpConstant %uint 2
%scope = OpConstant %uint 3
%dim = OpConstant %uint 16
%inA = OpConstant %uint 64
%inB = OpConstant %uint 65
%fzero = OpConstant %float 0
%fexpected = OpConstant %float 32
%matA = OpTypeCooperativeMatrixKHR %half %scope %dim %dim %zero
%matB = OpTypeCooperativeMatrixKHR %half %scope %dim %dim %one
%matC = OpTypeCooperativeMatrixKHR %float %scope %dim %dim %two
%pmatC = OpTypePointer Function %matC
%pf = OpTypePointer Function %float
%main = OpFunction %void None %ft
%entry = OpLabel
%local = OpVariable %pmatC Function
%pa = OpAccessChain %ptr %buf %zero %inA
%pb = OpAccessChain %ptr %buf %zero %inB
%au = OpLoad %uint %pa
%bu = OpLoad %uint %pb
%af = OpConvertUToF %float %au
%bf = OpConvertUToF %float %bu
%a = OpFConvert %half %af
%b = OpFConvert %half %bf
%ma = OpCompositeConstruct %matA %a
%mb = OpCompositeConstruct %matB %b
%mc = OpCompositeConstruct %matC %fzero
%result = OpCooperativeMatrixMulAddKHR %matC %ma %mb %mc
OpStore %local %result
%length = OpCooperativeMatrixLengthKHR %uint %matC
OpBranch %loop
%loop = OpLabel
%j = OpPhi %uint %zero %entry %next %cont
%bad = OpPhi %uint %zero %entry %badNext %cont
%more = OpULessThan %bool %j %length
OpLoopMerge %done %cont None
OpBranchConditional %more %body %done
%body = OpLabel
%componentPtr = OpAccessChain %pf %local %j
%component = OpLoad %float %componentPtr
%wrong = OpFUnordNotEqual %bool %component %fexpected
%inc = OpSelect %uint %wrong %one %zero
%badNext = OpIAdd %uint %bad %inc
OpBranch %cont
%cont = OpLabel
%next = OpIAdd %uint %j %one
OpBranch %loop
%done = OpLabel
%gidv = OpLoad %u3 %gid
%i = OpCompositeExtract %uint %gidv 0
%out = OpAccessChain %ptr %buf %zero %i
OpStore %out %bad
OpReturn
OpFunctionEnd
"""


def integer_dot_asm(i):
    bits=8 if i<=208 else 16
    signed=(i%2==1)
    op='OpSDotKHR' if signed else 'OpUDotKHR'
    result='%int' if signed else '%uint'
    caps='OpCapability DotProductInput4x8BitPackedKHR' if bits==8 else 'OpCapability Int16\nOpCapability DotProductInputAllKHR'
    narrow='s' if signed else 'u'
    types='' if bits==8 else f'%narrow = OpTypeInt 16 {1 if signed else 0}\n%vec = OpTypeVector %narrow 2'
    args=('%a %b PackedVectorFormat4x8BitKHR' if not signed else '%as %bs PackedVectorFormat4x8BitKHR') if bits==8 else '%as %bs'
    casts=('%as = OpBitcast %int %a\n%bs = OpBitcast %int %b' if signed else '') if bits==8 else '%as = OpBitcast %vec %a\n%bs = OpBitcast %vec %b'
    out='%answer' if not signed else '%raw'
    back='%raw = OpBitcast %uint %answer' if signed else ''
    return f"""OpCapability Shader
OpCapability GroupNonUniform
OpCapability DotProductKHR
{caps}
OpExtension "SPV_KHR_integer_dot_product"
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %wave %buf
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn LocalInvocationId
OpDecorate %wave BuiltIn SubgroupSize
OpDecorate %arr ArrayStride 4
OpMemberDecorate %block 0 Offset 0
OpDecorate %block Block
OpDecorate %buf DescriptorSet 0
OpDecorate %buf Binding 0
%void = OpTypeVoid
%ft = OpTypeFunction %void
%uint = OpTypeInt 32 0
%int = OpTypeInt 32 1
{types}
%u3 = OpTypeVector %uint 3
%pin = OpTypePointer Input %u3
%pinuint = OpTypePointer Input %uint
%gid = OpVariable %pin Input
%wave = OpVariable %pinuint Input
%arr = OpTypeRuntimeArray %uint
%block = OpTypeStruct %arr
%pblock = OpTypePointer StorageBuffer %block
%buf = OpVariable %pblock StorageBuffer
%ptr = OpTypePointer StorageBuffer %uint
%zero = OpConstant %uint 0
%c64 = OpConstant %uint 64
%c128 = OpConstant %uint 128
%c192 = OpConstant %uint 192
%main = OpFunction %void None %ft
%entry = OpLabel
%gidv = OpLoad %u3 %gid
%i = OpCompositeExtract %uint %gidv 0
%ia = OpIAdd %uint %i %c128
%ib = OpIAdd %uint %i %c192
%pa = OpAccessChain %ptr %buf %zero %ia
%pb = OpAccessChain %ptr %buf %zero %ib
%a = OpLoad %uint %pa
%b = OpLoad %uint %pb
{casts}
%answer = {op} {result} {args}
{back}
%po = OpAccessChain %ptr %buf %zero %i
OpStore %po {out}
%wi = OpIAdd %uint %i %c64
%wp = OpAccessChain %ptr %buf %zero %wi
%wv = OpLoad %uint %wave
OpStore %wp %wv
OpReturn
OpFunctionEnd
"""

glslc, src, out = sys.argv[1:]
with tempfile.TemporaryDirectory() as tmp:
    lines = ['#pragma once', '#include <cstdint>']
    compiler=subprocess.check_output([glslc,'--version'],text=True).strip()
    lines.append('static constexpr const char* fma_compiler_metadata = '+json.dumps(compiler)+';')
    for i in (0,1,2,3,5,4,6,7,8,9,10,11,12,13,14,*range(15,261)):
        spv = pathlib.Path(tmp) / f'test{i}.spv'
        if i in (4,6,7,12,13,14) or 207<=i<=210 or 225<=i<=238 or i in (244,245,246,259,260):
            assembler, validator = shutil.which('spirv-as'), shutil.which('spirv-val')
            asm=pathlib.Path(tmp)/f'test{i}.spvasm'
            asm.write_text(matrix_lane_asm() if i==4 else nibble_assembly(i) if i in (244,245,246,259,260) else dot_research_asm(i) if 225<=i<=238 else integer_dot_asm(i) if 207<=i<=210 else dot_asm(8 if i==6 else 16) if i in (6,7) else matrix_asm(i))
            ok=bool(assembler and validator)
            if ok:
                ok=subprocess.run([assembler,'--target-env','vulkan1.2',str(asm),'-o',str(spv)]).returncode==0
            if ok:
                ok=subprocess.run([validator,'--target-env','vulkan1.2',str(spv)]).returncode==0
        else:
            ok=subprocess.run([glslc, '--target-env=vulkan1.2', f'-DTEST={i}', '-fshader-stage=compute', src, '-o', str(spv)]).returncode==0
        if ok and i==4:
            t=subprocess.check_output([shutil.which('spirv-dis'),str(spv)],text=True)
            if not all(op in t for op in ('OpCooperativeMatrixMulAddKHR','OpCooperativeMatrixLengthKHR','OpFUnordNotEqual')):
                raise SystemExit('Cooperative matrix lane probe lost required operations')
        if ok and i>=207:
            validator=shutil.which('spirv-val')
            if not validator:raise SystemExit('integer/lane research requires spirv-val')
            subprocess.run([validator,'--target-env','vulkan1.2',str(spv)],check=True)
            if i in (244,245,246,259,260):
                t=subprocess.check_output([shutil.which('spirv-dis'),str(spv)],text=True)
                if len(re.findall(r'Op(?:S|U|SU)Dot(?:KHR)?\b',t))!=2 or 'OpBitFieldInsert' not in t:raise SystemExit(f'INT4 pair DOT control {i} lost unpack or DOT')
            if 225<=i<=238:
                t=subprocess.check_output([shutil.which('spirv-dis'),str(spv)],text=True)
                native=i<=230 or i in (231,233,235,237)
                if bool(re.search(r'Op(?:S|U|SU)Dot(?:AccSat)?(?:KHR)?\b',t))!=native:raise SystemExit(f'DOT control {i} opcode mismatch')
                if 235<=i<=238 and 'OpLoopMerge' not in t:raise SystemExit('DOT benchmark lost loop')
            if i==215:
                disassembler=shutil.which('spirv-dis')
                if not disassembler:raise SystemExit('shuffle test requires spirv-dis')
                shader_text=subprocess.check_output([disassembler,str(spv)],text=True)
                if 'OpGroupNonUniformShuffleXor' not in shader_text or not re.search(r'OpCapability GroupNonUniformShuffle\b',shader_text):
                    raise SystemExit('shader 215 lost required shuffle opcode or capability')
        if ok and 189<=i<207:
            disassembler, assembler, validator = (shutil.which(x) for x in ('spirv-dis','spirv-as','spirv-val'))
            if not all((disassembler,assembler,validator)):
                raise SystemExit('HP rounding boundary requires SPIRV-Tools')
            text=subprocess.check_output([disassembler,str(spv)],text=True)
            half=re.search(r'(%\w+)\s*=\s*OpTypeFloat\s+16',text)
            if not half or not re.search(r'OpFConvert\s+'+re.escape(half.group(1))+r'\s',text) or not re.search(r'OpExtInst .* Fma ',text):
                raise SystemExit(f'HP rounding {i} lost conversion or Fma')
            mode=(i-189)//6
            if mode:
                entry=re.search(r'OpEntryPoint GLCompute (%\w+)',text).group(1)
                mode16='RoundingModeRTE' if mode==1 else 'RoundingModeRTZ'
                for cap in sorted({mode16,'RoundingModeRTE'}):
                    text=text.replace('OpCapability Shader','OpCapability Shader\n               OpCapability '+cap,1)
                modes='OpExecutionMode '+entry+' '+mode16+' 16\n               OpExecutionMode '+entry+' RoundingModeRTE 32\n               '
                text=text.replace('OpExecutionMode '+entry+' LocalSize',modes+'OpExecutionMode '+entry+' LocalSize',1)
            asm=pathlib.Path(tmp)/f'round{i}.spvasm';asm.write_text(text)
            subprocess.run([assembler,'--target-env','vulkan1.2',str(asm),'-o',str(spv)],check=True)
            subprocess.run([validator,'--target-env','vulkan1.2',str(spv)],check=True)
        if ok and 129<=i<189:
            disassembler, assembler, validator = (shutil.which(x) for x in ('spirv-dis','spirv-as','spirv-val'))
            if not all((disassembler,assembler,validator)):
                raise SystemExit('HP extra requires SPIRV-Tools')
            text=subprocess.check_output([disassembler,str(spv)],text=True)
            if not re.search(r'OpTypeFloat\s+16',text) or not re.search(r'OpExtInst .* Fma ',text):
                raise SystemExit(f'HP extra {i} lost Float16/Fma')
            if i<165:
                half_type=re.search(r'(%\w+)\s*=\s*OpTypeFloat\s+16',text).group(1)
                if not re.search(r'OpFConvert\s+'+re.escape(half_type)+r'\s',text):
                    raise SystemExit(f'HP extra {i} lost FP16 conversion')
                mode=(i-129)//12
                if mode:
                    entry=re.search(r'OpEntryPoint GLCompute (%\w+)',text).group(1)
                    denorm='DenormPreserve' if mode==1 else 'DenormFlushToZero'
                    caps=[denorm,'SignedZeroInfNanPreserve']
                    for cap in caps:
                        text=text.replace('OpCapability Shader','OpCapability Shader\n               OpCapability '+cap,1)
                    modes=''.join('OpExecutionMode '+entry+' '+cap+' '+str(width)+'\n               ' for cap in caps for width in (16,32))
                    text=text.replace('OpExecutionMode '+entry+' LocalSize',modes+'OpExecutionMode '+entry+' LocalSize',1)
            else:
                if 'OpLoopMerge' not in text or len(re.findall(r'OpExtInst .* Fma ',text))!=4:
                    raise SystemExit(f'HP benchmark {i} lost loop or four FMA calls')
            asm=pathlib.Path(tmp)/f'extra{i}.spvasm';asm.write_text(text)
            subprocess.run([assembler,'--target-env','vulkan1.2',str(asm),'-o',str(spv)],check=True)
            subprocess.run([validator,'--target-env','vulkan1.2',str(spv)],check=True)
        if ok and 15<=i<129:
            # Require real F16 arithmetic, validate every new shader, and retain a
            # byte-for-byte fingerprint of the SPIR-V that will reach the driver.
            disassembler, assembler, validator = (shutil.which(x) for x in ('spirv-dis','spirv-as','spirv-val'))
            if not all((disassembler,assembler,validator)):
                raise SystemExit('FMA research requires spirv-dis, spirv-as and spirv-val')
            text=subprocess.check_output([disassembler,str(spv)],text=True)
            if not re.search(r'OpTypeFloat\s+16',text):
                raise SystemExit('FMA probe lost its Float16 type')
            split_control=((i-15)%3==2) if i<24 else ((i-24)%6==4) if i<42 else ((i-42)%9==7) if i<69 else ((i-69)%12%4==3)
            fma_builtin=(i<24 and not split_control) or (24<=i<42 and (i-24)%6 in (2,3,5)) or (42<=i<69 and (i-42)%9 in (0,1,2,3,6,8)) or (i>=69 and (i-69)%12%4 in (0,2))
            if split_control:
                if 'NoContraction' not in text or 'OpFMul' not in text or 'OpFAdd' not in text:
                    raise SystemExit('FMA split control lost NoContraction/mul/add')
            elif fma_builtin and not re.search(r'OpExtInst .* Fma ',text):
                raise SystemExit('FMA probe lost GLSL.std.450 Fma')
            if i>=24:
                half_type=re.search(r'(%\w+)\s*=\s*OpTypeFloat\s+16',text).group(1)
                if not re.search(r'OpFConvert\s+'+re.escape(half_type)+r'\s',text):
                    raise SystemExit('HP probe lost its FP32-to-FP16 conversion')
            if ((24<=i<42 and (i-24)%6 in (0,1)) or (42<=i<69 and (i-42)%9 in (4,5)) or (i>=69 and (i-69)%12%4==1)) and ('OpFMul' not in text or 'OpFAdd' not in text):
                raise SystemExit('HP mul/add reproducer lost arithmetic')
            mode=(i-15)//3 if i<24 else (i-24)//6 if i<42 else (i-42)//9 if i<69 else (i-69)//12
            if 42<=i<69 and (i-42)%9 in (1,5) and 'PushConstant' not in text:
                raise SystemExit('HP uniform-source probe lost push constants')
            if mode:
                # HPR modes 3/4 request RTZ32 as a control for the dynamic
                # s_round_mode changes observed in the proprietary compiler.
                half_rte=mode in (1,4)
                round16='RoundingModeRTE' if half_rte else 'RoundingModeRTZ'
                round32='RoundingModeRTZ' if i>=69 and mode in (3,4) else 'RoundingModeRTE'
                entry=re.search(r'OpEntryPoint GLCompute (%\w+)',text).group(1)
                caps={round16}
                if i>=24:caps.add(round32)
                for cap in sorted(caps):
                    text=text.replace('OpCapability Shader','OpCapability Shader\n               OpCapability '+cap,1)
                modes='OpExecutionMode '+entry+' '+round16+' 16\n               '
                if i>=24:modes+='OpExecutionMode '+entry+' '+round32+' 32\n               '
                text=text.replace('OpExecutionMode '+entry+' LocalSize', modes+'OpExecutionMode '+entry+' LocalSize',1)
            asm=pathlib.Path(tmp)/f'fma{i}.spvasm';asm.write_text(text)
            subprocess.run([assembler,'--target-env','vulkan1.2',str(asm),'-o',str(spv)],check=True)
            subprocess.run([validator,'--target-env','vulkan1.2',str(spv)],check=True)
        if not ok:
            if i>=15:
                raise SystemExit(f'Required research shader {i} failed to compile')
            if i not in (4,6,7,8,9,10,11,12,13,14):
                raise SystemExit(1)
            print(f'Optional shader {i} unavailable at build time')
            lines.append(f'static constexpr bool has_probe{i} = false;')
            lines.append(f'static constexpr uint32_t probe{i}[] = {{0}};')
            continue
        if i in (4,6,7,8,9,10,11,12,13,14): lines.append(f'static constexpr bool has_probe{i} = true;')
        data=spv.read_bytes()
        words=struct.unpack('<'+'I'*(len(data)//4),data)
        lines.append(f'static constexpr uint32_t probe{i}[] = {{'+','.join(hex(w) for w in words)+'};')
    pathlib.Path(out).write_text('\n'.join(lines)+'\n')
