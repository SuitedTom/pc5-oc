// SPDX-License-Identifier: GPL-3.0-or-later
// Makes the Microsoft.CSharp that rph_inside.asi has in it, from Wine Mono's own (MIT):
//   mono make_csharp.exe MICROSOFT.CSHARP.DLL REFERENCES_FOLDER OUT.DLL
//
// RAGE Plugin Hook reads how the arguments of a dynamic call are passed from two private fields of
// .NET Framework's Microsoft.CSharp: CSharpArgumentInfo.m_flags, and m_argumentInfo, a List of them,
// in CSharpInvokeMemberBinder. Wine Mono's has the same under other names, and the second as an
// array. This renames the first (and m_name with it) and adds the second, filled at the end of
// each constructor; the rest is as it was.
using System;
using System.Linq;
using Mono.Cecil;
using Mono.Cecil.Cil;

static class MakeCSharp
{
    static void Main(string[] args)
    {
        var resolver = new DefaultAssemblyResolver();
        resolver.AddSearchDirectory(args[1]);
        var assembly = AssemblyDefinition.ReadAssembly(args[0], new ReaderParameters { AssemblyResolver = resolver });
        var module = assembly.MainModule;
        var corlib = module.TypeSystem.CoreLibrary;
        var info = module.GetType("Microsoft.CSharp.RuntimeBinder.CSharpArgumentInfo");
        var binder = module.GetType("Microsoft.CSharp.RuntimeBinder.CSharpInvokeMemberBinder");

        info.Fields.Single(f => f.Name == "<Flags>k__BackingField").Name = "m_flags";
        info.Fields.Single(f => f.Name == "<Name>k__BackingField").Name = "m_name";

        // List<CSharpArgumentInfo>, and its constructor from an IEnumerable<T>
        var list = new TypeReference("System.Collections.Generic", "List`1", module, corlib);
        list.GenericParameters.Add(new GenericParameter(list));
        var sequence = new TypeReference("System.Collections.Generic", "IEnumerable`1", module, corlib);
        sequence.GenericParameters.Add(new GenericParameter(sequence));
        var ofInfo = new GenericInstanceType(list);
        ofInfo.GenericArguments.Add(info);
        var make = new MethodReference(".ctor", module.TypeSystem.Void, ofInfo) { HasThis = true };
        var from = new GenericInstanceType(sequence);
        from.GenericArguments.Add(list.GenericParameters[0]);
        make.Parameters.Add(new ParameterDefinition(from));

        // m_argumentInfo = new List<CSharpArgumentInfo>(_argumentInfo), before each constructor returns
        var given = binder.Fields.Single(f => f.Name == "_argumentInfo");
        var field = new FieldDefinition("m_argumentInfo", FieldAttributes.Private, ofInfo);
        binder.Fields.Add(field);
        int exits = 0;
        foreach (var constructor in binder.Methods.Where(m => m.IsConstructor && !m.IsStatic))
        {
            var il = constructor.Body.GetILProcessor();
            foreach (var ret in constructor.Body.Instructions.Where(i => i.OpCode == OpCodes.Ret).ToArray())
            {
                ret.OpCode = OpCodes.Nop;   // what jumped to it still does
                var at = ret;
                foreach (var next in new[] { il.Create(OpCodes.Ldarg_0), il.Create(OpCodes.Ldarg_0), il.Create(OpCodes.Ldfld, given),
                                             il.Create(OpCodes.Newobj, make), il.Create(OpCodes.Stfld, field), il.Create(OpCodes.Ret) })
                {
                    il.InsertAfter(at, next);
                    at = next;
                }
                exits++;
            }
        }
        if (exits == 0) throw new InvalidOperationException("no constructor to change");
        assembly.Write(args[2]);
    }
}
