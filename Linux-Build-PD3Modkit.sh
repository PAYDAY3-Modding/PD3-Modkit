#!/usr/bin/env bash

NC='\033[0m'

RED='\033[0;31m'

GREEN='\033[0;32m'

BLUE='\033[0;34m'

LBLUE='\033[1;34m'

ORANGE='\033[0;33m'

DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )

SVD="$DIR/Tools/LinuxSaved.txt"

# Functions

EnterUEDIR() {
    read -p "Enter Custom UE5's directory (example: $HOME/.wine/drive_c/UE5_PD3/): " UEDIR
    if [ -z "$UEDIR" ]
            then
                printf "${RED}Directory input is empty${NC}\n"
                EnterUEDIR
            else
                VerifyUEDIR
    fi
}

VerifyUEDIR() {
    if [ -z "$UEDIR" ]
        then
            printf "${RED}Directory input is empty${NC}\n"
            EnterUEDIR
        else
            if [ -f "$UEDIR/Engine/Binaries/Win64/UnrealEditor.exe" ]
                then
                    sed -i "2s|.*|$UEDIR|" $SVD
                    UEWine=$(winepath -w $UEDIR)
                    ProjWine=$(winepath -w $DIR)
                else
                    printf "${RED}$UEDIR is not a valid directory${NC}\n"
                    EnterUEDIR
            fi
    fi
}

ConfirmUEDIR() {
    read -p "Do you want to use this directory? (y/n): " SVDC
    if [ "$SVDC" = "y" ] || [ "$SVDC" = "Y" ]
        then
            VerifyUEDIR
        else
            if [ "$SVDC" = "n" ] || [ "$SVDC" = "N" ]
                then
                    EnterUEDIR
                else
                    printf "${ORANGE}Invalid Input${NC}\n"
                    ConfirmUEDIR
            fi

    fi
}

BuildProject() {
    read -p "Press Enter to build your Modkit Project (requires powershell)"
    printf "${NC}Building in 3..."
    sleep 1
    printf "2..."
    sleep 1
    printf "1...\n"
    sleep 1
    sed -i "s|\\\$include = \\\$file.FullName.Replace.*|\\\$include = \"../../NativeClasses/\\\$relative\"|" "$DIR/Plugins/Suzie/Tools/GenerateNativeBodies.ps1"
    if ! pwsh -NoProfile -File "$DIR/Plugins/Suzie/Tools/GenerateNativeBodies.ps1"
        then
            printf "${RED}Failed to generate native body registrations (is powershell installed?)\n"
            exit 1
        else
            printf "${GREEN}Successfully generated native body registrations${NC}\n"
    fi
    if WINEDEBUG=fixme-all wine cmd /c "$UEWine\Engine\Build\BatchFiles\Build.bat" PAYDAY3Editor Win64 Development -Project="$ProjWine\PAYDAY3.uproject" -WaitMutex -2022 -architecture=x64
        then
            printf "${GREEN}Successfully built the Modkit Project!"
            exit 1
        else
            printf "${RED}Failed to build the Modkit Project!"
            exit 1
    fi
}

RebuildProject() {
    read -p "Do you want to rebuild the Modkit Project? (y/n): " RBPJC
    if [ "$RBPJC" = "y" ] || [ "$RBPJC" = "Y" ]
        then
            read -p "Press Enter to rebuild your Modkit Project (requires powershell)"
            printf "${NC}Rebuilding in 3..."
            sleep 1
            printf "2..."
            sleep 1
            printf "1...\n"
            sleep 1
            rm -rf $DIR/Intermediate
            rm -rf $DIR/Plugins/CrimeFactory/Intermediate/
            rm -rf $DIR/Plugins/Suzie/Intermediate/
            rm -rf $DIR/Plugins/Wwise/Intermediate/
            sed -i "s|\\\$include = \\\$file.FullName.Replace.*|\\\$include = \"../../NativeClasses/\\\$relative\"|" "$DIR/Plugins/Suzie/Tools/GenerateNativeBodies.ps1"
            if pwsh -NoProfile -File "$DIR/Plugins/Suzie/Tools/GenerateNativeBodies.ps1"
                then
                    printf "${GREEN}Successfully generated native body registrations${NC}\n"
                else
                    printf "${RED}Failed to generate native body registrations (is powershell installed?)\n"
                    exit 1
            fi
            if WINEDEBUG=fixme-all wine cmd /c "$UEWine\Engine\Build\BatchFiles\Build.bat" PAYDAY3Editor Win64 Development -Project="$ProjWine\PAYDAY3.uproject" -WaitMutex -2022 -architecture=x64
                then
                    printf "${GREEN}Successfully rebuilt the Modkit Project!"
                    exit 1
                else
                    printf "${RED}Failed to rebuild the Modkit Project!"
                    exit 1
            fi
        else
            if [ "$RBPJC" = "n" ] || [ "$RBPJC" = "N" ]
                then
                    printf "${NC}Refused rebuilding, exiting..."
                    exit 1
                else
                    printf "${ORANGE}Invalid Input${NC}\n"
                    RebuildProject
            fi
    fi
}

# Start/check if the txt file exists

if [ -f "$SVD" ] && [ -s "$SVD" ]
    then
        UEDIR=$(sed -n '2p' $SVD)
        if [ "$UEDIR" = "" ]
            then
                sed -i '2c\NAN' $SVD
        fi
        if [ "$UEDIR" = "NAN" ]
            then
                EnterUEDIR
            else
                printf "${BLUE}$UEDIR${NC}\n"
                if [ -z "$UEDIR" ]
                    then
                        EnterUEDIR
                    else
                        ConfirmUEDIR
                fi
        fi
    else
        printf "${ORANGE}LinuxSaved.txt was missing or empty, creating new one${NC}\n"
        cat << 'EOF' > "$SVD"
NAN
NAN
EOF
        EnterUEDIR
fi

# Check if build.bat exists

if [ ! -f "$UEDIR/Engine/Build/BatchFiles/Build.bat" ]
    then
        printf "${RED}Build.bat not found"
        exit 1
fi

# Check if project has been built

if [ ! -d "$DIR/Intermediate" ] || [ ! -d "$DIR/Plugins/CrimeFactory/Intermediate/" ] || [ ! -d "$DIR/Plugins/Suzie/Intermediate/" ] || [ ! -d "$DIR/Plugins/Wwise/Intermediate/" ]
    then
        printf "${LBLUE}This project has yet to be built!${NC}\n"
        BuildProject
    else
        printf "${ORANGE}This project has already been built!${NC}\n"
        RebuildProject
fi




