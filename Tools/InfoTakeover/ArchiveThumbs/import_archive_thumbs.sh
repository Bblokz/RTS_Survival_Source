#!/bin/sh
# Imports the archive pictures headless (Development commandlet, never the open editor). Run make_archive_thumbs.py first.
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_Survival
LOG=$ROOT/Saved/Logs/ArchiveThumbsImport.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $ROOT/RTS_Survival.uproject \
  -run=pythonscript -script=$ROOT/Source/Tools/InfoTakeover/ArchiveThumbs/import_archive_thumbs.py -unattended -nullrhi \
  -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
grep -E "ARCHIVE_THUMBS|LogPython: Error" $LOG | cut -c1-300
