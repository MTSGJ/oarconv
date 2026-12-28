Avatar data files for the non-mesh (system) avatars of OAR Converter (exported by default;
disabled with the --noavatar option)

The data files are NOT included in OAR Converter. Copy them yourself into this directory
(or into a "character" directory under another assets directory given by the -a option of
oarconv or by the assets folder of OARConvWin).

    avatar_lad.xml          visual parameters, morph and skeletal parameters, attachment points
    avatar_skeleton.xml     skeleton (bones and collision volumes)
    avatar_hair.llm         base meshes (Linden Binary Mesh 1.0)
    avatar_head.llm
    avatar_eyelashes.llm
    avatar_upper_body.llm
    avatar_lower_body.llm
    avatar_eye.llm
    avatar_skirt.llm

These files are in the "character" directory of a Second Life Viewer installation, and in
indra/newview/character/ of the Second Life Viewer Source Code
(https://github.com/secondlife/viewer). The non-mesh avatar support was developed with the
files of commit e88338301a9f8ef8f2b32cd49eebe757309c5531.

The files themselves have no license notice. The viewer repository contains
doc/LICENSE-source.txt (LGPL 2.1 for the source code, "clearly marked on each source file")
and doc/LICENSE-logos.txt (CC BY-SA 3.0 for "the Second Life viewer artwork and other works
in the files distributed with this Notice"). It has not been confirmed which of them applies
to these data files, so OAR Converter does not redistribute them. Use them under the terms
that apply to your copy.

If the files are not found or are invalid, oarconv prints a warning once (when the first
appearance notecard is found) and converts the objects without avatars.
