param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Icon
)

$ErrorActionPreference = 'Stop'
if (-not ('RadioBloodIcon' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

public static class RadioBloodIcon
{
    private const int IconImage = 3;
    private const int IconGroup = 14;
    private const int AppIcon = 101;

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr BeginUpdateResource(string path, bool deleteExisting);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool UpdateResource(IntPtr update, IntPtr type, IntPtr id,
        ushort language, byte[] data, uint length);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool EndUpdateResource(IntPtr update, bool discard);

    public static void Embed(string executable, string icon)
    {
        byte[] ico = File.ReadAllBytes(icon);
        using (var reader = new BinaryReader(new MemoryStream(ico)))
        using (var group = new MemoryStream())
        using (var writer = new BinaryWriter(group))
        {
            if (reader.ReadUInt16() != 0 || reader.ReadUInt16() != 1)
                throw new InvalidDataException("Expected a Windows icon file.");
            ushort count = reader.ReadUInt16();
            writer.Write(ico, 0, 6);

            IntPtr update = BeginUpdateResource(executable, false);
            if (update == IntPtr.Zero) throw new Win32Exception();
            bool ready = false;
            try
            {
                for (int frame = 0; frame < count; frame++)
                {
                    // The group directory replaces each file offset with an image resource ID.
                    writer.Write(reader.ReadBytes(8));
                    int length = reader.ReadInt32();
                    int offset = reader.ReadInt32();
                    ushort id = (ushort)(frame + 1);
                    writer.Write(length);
                    writer.Write(id);
                    byte[] data = new byte[length];
                    Buffer.BlockCopy(ico, offset, data, 0, length);
                    WriteResource(update, IconImage, id, data);
                }
                WriteResource(update, IconGroup, AppIcon, group.ToArray());
                ready = true;
            }
            finally
            {
                if (!EndUpdateResource(update, !ready) && ready) throw new Win32Exception();
            }
        }
    }

    private static void WriteResource(IntPtr update, int type, int id, byte[] data)
    {
        if (!UpdateResource(update, (IntPtr)type, (IntPtr)id, 0, data, (uint)data.Length))
            throw new Win32Exception();
    }
}
'@
}

[RadioBloodIcon]::Embed((Resolve-Path -LiteralPath $Executable).Path, (Resolve-Path -LiteralPath $Icon).Path)
