#!/usr/bin/env bash

NC='\033[0m'

RED='\033[0;31m'

GREEN='\033[0;32m'

LBLUE='\033[1;34m'

DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )

if [ -d "$DIR/Mods/JukeboxMod/.git" ]
    then
        printf "${LBLUE}JukeboxMod already installed, checking for updates...${NC}\n"
        if WINEDEBUG=fixme-all wine cmd /c git -C $DIR/Mods/JukeboxMod pull --ff-only origin master
            then
                printf "${GREEN}JukeboxMod is up to date\n"
            else
                printf "${RED}JukeboxMod failed to update\n"
        fi
    else
        printf "${LBLUE}Installing JukeboxMod...${NC}\n"
        if WINEDEBUG=fixme-all wine cmd /c git -C $DIR/Mods/ clone --branch master https://github.com/braidy08/JukeboxMod.git
            then
                printf "${GREEN}JukeboxMod is installed\n"
            else
                printf "${RED}JukeboxMod failed to install\n"
        fi
fi
