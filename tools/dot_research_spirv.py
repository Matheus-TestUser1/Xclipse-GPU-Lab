"""Explicit SPIR-V DOT vs expanded controls; no GPU ISA injection."""
def assembly(i):
    assert 225<=i<=238
    native=i<=230 or i in (231,233,235,237)
    sat=i<=230 and i%2==0
    kind=(i-225)//2 if i<=230 else int(i in (233,234))
    bench=i>=235
    matrix=231<=i<=234
    caps='OpCapability DotProductKHR\nOpCapability DotProductInput4x8BitPackedKHR\nOpExtension "SPV_KHR_integer_dot_product"' if native else ''
    main=[]
    def emit(s): main.append(s)
    def load(n,idx):
        emit(f'%p{n} = OpAccessChain %ptr %buf %u0 {idx}')
        emit(f'%{n} = OpLoad %uint %p{n}')
    def add(n,a,b):emit(f'%{n} = OpIAdd %uint {a} {b}')
    def mul(n,a,b):emit(f'%{n} = OpIMul %uint {a} {b}')
    def dot(n,a,b,acc):emit(f'%{n} = OpFunctionCall %uint %dot {a} {b} {acc}')
    if matrix:
        emit('%row = OpUDiv %uint %i %u8')
        emit('%col = OpUMod %uint %i %u8')
        mul('ra','%row','%u4');mul('cb','%col','%u4')
        acc='%u0'
        for k in range(4):
            add(f'ai{k}','%ra',f'%u{128+k}')
            add(f'bi{k}','%cb',f'%u{192+k}')
            load(f'a{k}',f'%ai{k}');load(f'b{k}',f'%bi{k}')
            dot(f'r{k}',f'%a{k}',f'%b{k}',acc)
            acc=f'%r{k}'
        result=acc
    else:
        add('ai','%i','%u128');add('bi','%i','%u192');add('ci','%i','%u256')
        load('a','%ai');load('b','%bi');load('seed','%ci')
        if bench:
            add('ni','%i','%u320');load('count','%ni')
            emit('%lt = OpULessThan %bool %count %u128')
            emit('%limit = OpSelect %uint %lt %count %u128')
            emit('OpBranch %loop')
            emit('%loop = OpLabel')
            emit('%j = OpPhi %uint %u0 %entry %jn %cont')
            emit('%acc = OpPhi %uint %seed %entry %rn %cont')
            emit('%more = OpULessThan %bool %j %limit')
            emit('OpLoopMerge %done %cont None')
            emit('OpBranchConditional %more %body %done')
            emit('%body = OpLabel')
            emit('%aj = OpBitwiseXor %uint %a %j')
            dot('rn','%aj','%b','%acc')
            emit('OpBranch %cont')
            emit('%cont = OpLabel')
            add('jn','%j','%u1')
            emit('OpBranch %loop')
            emit('%done = OpLabel')
            result='%acc'
        else:
            dot('r','%a','%b','%seed');result='%r'
    if bench:
        emit('%gv = OpLoad %u3 %group')
        emit('%gx = OpCompositeExtract %uint %gv 0')
        mul('base','%gx','%u64');add('idx','%base','%i')
        add('oi','%idx','%u640');add('wi','%idx','%u2688')
    else:
        add('oi','%i','%u0');add('wi','%i','%u64')
    emit('%po = OpAccessChain %ptr %buf %u0 %oi')
    emit(f'OpStore %po {result}')
    emit('%pw = OpAccessChain %ptr %buf %u0 %wi')
    emit('%wv = OpLoad %uint %wave')
    emit('OpStore %pw %wv')
    emit('OpReturn\nOpFunctionEnd')
    body=[]
    if native:
        typ='%uint' if kind==1 else '%int'
        a='%da';b='%db';acc='%dc'
        if kind!=1:
            body.append('%sa = OpBitcast %int %da')
            a='%sa'
            if kind==0:
                body.append('%sb = OpBitcast %int %db');b='%sb'
            body.append('%sc = OpBitcast %int %dc');acc='%sc'
        op=['SDot','UDot','SUDot'][kind]
        if sat:
            body.append(f'%d = Op{op}AccSatKHR {typ} {a} {b} {acc} PackedVectorFormat4x8BitKHR')
            if kind!=1:body.append('%ret = OpBitcast %uint %d')
            else:body.append('%ret = OpCopyObject %uint %d')
        else:
            body.append(f'%d = Op{op}KHR {typ} {a} {b} PackedVectorFormat4x8BitKHR')
            if kind!=1:body.append('%du = OpBitcast %uint %d')
            else:body.append('%du = OpCopyObject %uint %d')
            body.append('%ret = OpIAdd %uint %du %dc')
    else:
        if kind==0:
            body.extend(['%sa = OpBitcast %int %da','%sb = OpBitcast %int %db'])
        acc='%dc'
        for k in range(4):
            if kind==0:
                body.extend([f'%x{k} = OpBitFieldSExtract %int %sa %u{k*8} %u8',f'%y{k} = OpBitFieldSExtract %int %sb %u{k*8} %u8',f'%m{k} = OpIMul %int %x{k} %y{k}',f'%mu{k} = OpBitcast %uint %m{k}'])
            else:
                body.extend([f'%x{k} = OpBitFieldUExtract %uint %da %u{k*8} %u8',f'%y{k} = OpBitFieldUExtract %uint %db %u{k*8} %u8',f'%mu{k} = OpIMul %uint %x{k} %y{k}'])
            body.append(f'%s{k} = OpIAdd %uint {acc} %mu{k}');acc=f'%s{k}'
        body.append(f'%ret = OpCopyObject %uint {acc}')
    constants='\n'.join(f'%u{n} = OpConstant %uint {n}' for n in sorted({0,1,4,8,16,24,64,128,129,130,131,192,193,194,195,256,320,640,2688}))
    return f"""OpCapability Shader
OpCapability GroupNonUniform
{caps}
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %group %wave %buf
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn LocalInvocationId
OpDecorate %group BuiltIn WorkgroupId
OpDecorate %wave BuiltIn SubgroupSize
OpDecorate %arr ArrayStride 4
OpMemberDecorate %block 0 Offset 0
OpDecorate %block Block
OpDecorate %buf DescriptorSet 0
OpDecorate %buf Binding 0
%void = OpTypeVoid
%bool = OpTypeBool
%uint = OpTypeInt 32 0
%int = OpTypeInt 32 1
%ft = OpTypeFunction %void
%dt = OpTypeFunction %uint %uint %uint %uint
%u3 = OpTypeVector %uint 3
%pin = OpTypePointer Input %u3
%pinuint = OpTypePointer Input %uint
%gid = OpVariable %pin Input
%group = OpVariable %pin Input
%wave = OpVariable %pinuint Input
%arr = OpTypeRuntimeArray %uint
%block = OpTypeStruct %arr
%pblock = OpTypePointer StorageBuffer %block
%buf = OpVariable %pblock StorageBuffer
%ptr = OpTypePointer StorageBuffer %uint
{constants}
%main = OpFunction %void None %ft
%entry = OpLabel
%gidv = OpLoad %u3 %gid
%i = OpCompositeExtract %uint %gidv 0
{chr(10).join(main)}
%dot = OpFunction %uint None %dt
%da = OpFunctionParameter %uint
%db = OpFunctionParameter %uint
%dc = OpFunctionParameter %uint
%dentry = OpLabel
{chr(10).join(body)}
OpReturnValue %ret
OpFunctionEnd
"""


def nibble_assembly(i):
    """Unpack eight nibbles into two packed byte vectors, then explicit DOT4 x2."""
    assert i in (244,245,246,259,260)
    k={244:0,245:1,246:2,259:0,260:1}[i]
    text=assembly({244:225,245:227,246:229,259:231,260:233}[i])
    extra='\n'.join(f'%u{n} = OpConstant %uint {n}' for n in (12,20,28))
    text=text.replace('%main = OpFunction',extra+'\n%main = OpFunction',1)
    body=[]
    def pack(which,signed):
        source='%d'+which.lower()
        typ='%int' if signed else '%uint'
        if signed:
            body.append(f'%n{which} = OpBitcast %int {source}')
            source=f'%n{which}'
        ret=[]
        for half in range(2):
            acc='%u0'
            for j in range(4):
                name=f'%n{which}{half}{j}'
                op='OpBitFieldSExtract' if signed else 'OpBitFieldUExtract'
                body.append(f'{name} = {op} {typ} {source} %u{(half*4+j)*4} %u4')
                if signed:
                    body.append(f'{name}u = OpBitcast %uint {name}');name+='u'
                out=f'%pack{which}{half}{j}'
                body.append(f'{out} = OpBitFieldInsert %uint {acc} {name} %u{j*8} %u8')
                acc=out
            if signed:
                body.append(f'%signed{which}{half} = OpBitcast %int {acc}')
                acc=f'%signed{which}{half}'
            ret.append(acc)
        return ret
    a=pack('A',k!=1)
    b=pack('B',k==0)
    typ='%uint' if k==1 else '%int'
    op=['SDot','UDot','SUDot'][k]
    for h in range(2):
        body.append(f'%d{h} = Op{op}KHR {typ} {a[h]} {b[h]} PackedVectorFormat4x8BitKHR')
        if k!=1:body.append(f'%du{h} = OpBitcast %uint %d{h}')
        else:body.append(f'%du{h} = OpCopyObject %uint %d{h}')
    body.extend(['%sum = OpIAdd %uint %du0 %du1','%ret = OpIAdd %uint %sum %dc'])
    start=text.index('%dentry = OpLabel')+len('%dentry = OpLabel')
    end=text.index('OpReturnValue %ret',start)
    return text[:start]+'\n'+'\n'.join(body)+'\n'+text[end:]
