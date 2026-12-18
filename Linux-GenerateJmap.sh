#!/usr/bin/env bash

sleep 3000 &

NC='\033[0m'

RED='\033[0;31m'

GREEN='\033[0;32m'

BLUE='\033[0;34m'

LBLUE='\033[1;34m'

ORANGE='\033[0;33m'

DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )

SVD="$DIR/Tools/LinuxSaved.txt"

# Functions

resume() {
    if kill -CONT "$PID" 2>/dev/null
        then
            printf "\n${NC}Resumed PAYDAY 3 just in case\n"
    fi
}

EnterGDIR() {
    read -p "Enter PAYDAY 3's directory (steamapps/common/PAYDAY3): " GDIR
    if [ -z "$GDIR" ]
            then
                printf "${RED}Directory input is empty${NC}\n"
                EnterGDIR
            else
                VerifyGDIR
    fi
}

VerifyGDIR() {
    if [ -z "$GDIR" ]
        then
            printf "${RED}Directory input is empty${NC}\n"
            EnterGDIR
        else
            if [ -f "$GDIR/PAYDAY3.exe" ]
                then
                    sed -i "1s|.*|$GDIR|" $SVD
                else
                    printf "${RED}$GDIR is not a valid directory${NC}\n"
                    EnterGDIR
            fi
    fi
}

ConfirmGDIR() {
    read -p "Do you want to use this directory? (y/n): " SVDC
    if [ "$SVDC" = "y" ] || [ "$SVDC" = "Y" ]
        then
            VerifyGDIR
        else
            if [ "$SVDC" = "n" ] || [ "$SVDC" = "N" ]
                then
                    EnterGDIR
                else
                    printf "${ORANGE}Invalid Input${NC}\n"
                    ConfirmGDIR
            fi

    fi
}

BuildJmapDumper() {
    if [ "$JMDR" = "y" ]
        then
            read -p "Press Enter to recompile Jmap Dumper (requires Rust/rustup)"
            rm -rf $DIR/Tools/jmap/target/release
            rm $DIR/Tools/jmap_dumper
            printf "${LBLUE}Compiling jmap_dumper...${NC}\n"
            cd $DIR/Tools/jmap/jmap_dumper
            if cargo build --release
                then
                    printf "${GREEN}Compiling jmap_dumper completed${NC}\n"
                    cd $DIR
                    cp $DIR/Tools/jmap/target/release/jmap_dumper $DIR/Tools
                else
                    printf "${RED}Compiling jmap_dumper FAILED${NC}\n"
                    exit 1
            fi
    fi

    if [ -f "$DIR/Tools/jmap/target/release/jmap_dumper" ]
        then
            read -p "jmap_dumper has already been compiled, do you want to re-compile it? (y/n): " RBJD
            if [ "$RBJD" = "y" ] || [ "$RBJD" = "Y" ]
                then
                    rm -rf $DIR/Tools/jmap/target/release
                    rm $DIR/Tools/jmap_dumper
                    printf "${LBLUE}Compiling jmap_dumper...${NC}\n"
                    cd $DIR/Tools/jmap/jmap_dumper
                    if cargo build --release
                        then
                            printf "${GREEN}Compiling jmap_dumper completed${NC}\n"
                            cd $DIR
                            cp $DIR/Tools/jmap/target/release/jmap_dumper $DIR/Tools
                        else
                            printf "${RED}Compiling jmap_dumper FAILED${NC}\n"
                            exit 1
                    fi
                else
                    if [ "$RBJD" = "n" ] || [ "$RBJD" = "N" ]
                        then
                            cp $DIR/Tools/jmap/target/release/jmap_dumper $DIR/Tools
                            printf "${LBLUE}Copied compiled application over${NC}\n"
                        else
                            printf "${ORANGE}Invalid Input${NC}\n"
                            BuildJmapDumper
                    fi
            fi
        else
            printf "${LBLUE}Compiling jmap_dumper...${NC}\n"
            cd $DIR/Tools/jmap/jmap_dumper
            if cargo build --release
                then
                    printf "${GREEN}Compiling jmap_dumper completed${NC}\n"
                    cd $DIR
                    cp $DIR/Tools/jmap/target/release/jmap_dumper $DIR/Tools
                else
                    printf "${RED}Compiling jmap_dumper FAILED${NC}\n"
                    exit 1
            fi
    fi
}

# Start/check if the txt file exists

if [ -f "$SVD" ] && [ -s "$SVD" ]
    then
        GDIR=$(sed -n '1p' $SVD)
        if [ "$GDIR" = "" ]
            then
                UEDIR=$(sed -n '2p' $SVD)
                if [ "$UEDIR" = "" ]
                    then
                        echo "NAN" > $SVD
                    else
                        sed -i '1c\NAN' $SVD
                fi

        fi
        if [ "$GDIR" = "NAN" ]
            then
                EnterGDIR
            else
                printf "${BLUE}$GDIR${NC}\n"
                if [ -z "$GDIR" ]
                    then
                        EnterGDIR
                    else
                        ConfirmGDIR
                fi
        fi
    else
        printf "${ORANGE}LinuxSaved.txt was missing or empty, creating new one${NC}\n"
        cat << 'EOF' > "${DIR}/Tools/LinuxSaved.txt"
NAN
NAN
EOF
        EnterGDIR
fi

# Check if mods/UE4SS are installed

if [ -d "$GDIR/PAYDAY3/Content/Paks/~mods" ]
    then
        _mods=$(ls -A "$GDIR/PAYDAY3/Content/Paks/~mods")
    else
        printf "${LBLUE}PAYDAY3/Content/Paks/~mods directory does not exist\n"
        _mods="NA"
fi

if [ -d "$GDIR/PAYDAY3/Mods" ]
    then
        mods=$(ls -A "$GDIR/PAYDAY3/Mods")
    else
        printf "${LBLUE}PAYDAY3/Mods directory does not exist\n"
        mods="NA"
fi

if [ -f "$GDIR/PAYDAY3/Binaries/Win64/dwmapi.dll" ]
    then
        UE4SS="dwmapi.dll"
    else
        UE4SS="NA"
fi

if [ "$_mods" = "NA" ]
    then
        printf "${LBLUE}Skipping ~mods...\n"
    else
        if [ -z $_mods ]
        then
            printf "${GREEN}~mods is empty\n"
        else
            printf "${RED}Remove all mods within PAYDAY3/Content/Paks/~mods\n"
            exit 1
        fi
fi

if [ "$mods" = "NA" ]
    then
        printf "${LBLUE}Skipping PDML mods...\n"
    else
        if [ -z $mods ]
            then
                printf "${GREEN}PDML mods is empty\n"
            else
                printf "${RED}Remove all mods within PAYDAY3/Mods\n"
                exit 1
        fi
fi

if [ "$UE4SS" = "NA" ]
    then
        printf "${GREEN}UE4SS is not installed\n"
    else
        printf "${RED}Remove UE4SS\n"
        exit 1
fi

# Check if DynamicClasses directory exists

if [ -d "$DIR/Content/DynamicClasses" ]
    then
        printf "${BLUE}Content/DynamicClasses is already present\n"
    else
        printf "${ORANGE}Content/DynamicClasses does not exist, creating...\n"
        mkdir $DIR/Content/DynamicClasses
fi

# Check if jmap_dumper exists

if [ -d "$DIR/Tools/jmap/.git" ]
    then
        printf "${GREEN}Jmap Dumper git was found, checking for updates...${NC}\n"
        if JMDV=$(git -C $DIR/Tools/jmap rev-parse HEAD)
            then
                JMDVC="y"
        fi
        if git -C $DIR/Tools/jmap pull --ff-only origin master
            then
                printf "${GREEN}Jmap Dumper git is up to date${NC}\n"
                JMDU=$(git -C $DIR/Tools/jmap rev-parse HEAD)
                if [ "JMDVC" = "y" ]
                    then
                        if [ "$JMDV" != "$JMDU" ]
                            then
                                printf "${ORANGE}Jmap Dumper was updated, you must recompile${NC}\n"
                                JMDR="y"
                        fi
                fi
            else
                printf "${RED}Jmap Dumper git failed to update${NC}\n"
                exit 1
        fi
    else
        printf "${RED}Jmap Dumper was not found${NC}\n"
        read -p "Press Enter to download Jmap Dumper (requires git)"
        if git -C $DIR/Tools clone --branch master https://github.com/NadzW/jmap
            then
                printf "${GREEN}Jmap Dumper git is installed${NC}\n"
            else
                printf "${RED}Jmap Dumper git failed to installed${NC}\n"
                exit 1
        fi
fi

if [ -f "$DIR/Tools/jmap_dumper" ]
    then
        printf "${GREEN}Tools/jmap_dumper found\n"
        if [ "$JMDR" = "y" ]
            then
                printf "${ORANGE}jmap_dumper needs to be recompiled\n"
                BuildJmapDumper
        fi
    else
        printf "${RED}Tools/jmap_dumper not found${NC}\n"
        read -p "Press Enter to compile jmap_dumper (requires Rust/rustup)"
        BuildJmapDumper
fi

# Resume PAYDAY 3 when script ends

trap resume EXIT

# Check if PAYDAY 3 is running and generate .jmap

PID=$(pgrep -f PAYDAY3-Win64-Shipping.exe)

if [ -z "$PID" ]
    then
        printf "${RED}PAYDAY 3 is not running!\n"
        exit 1
    else
        printf "${GREEN}PAYDAY 3 found!${NC}\n"
        if [ -f "$DIR/Content/DynamicClasses/PD3.jmap" ]
            then
                printf "${ORANGE}PD3.jmap already exists${NC}\n"
                rm $DIR/Content/DynamicClasses/PD3.jmap -i
                if [ -f "$DIR/Content/DynamicClasses/PD3.jmap" ]
                    then
                        printf "${NC}Refused deletion, cancelling operation"
                        exit 1
                    else
                        read -p "Press Enter to generate your .jmap"
                fi
            else
                read -p "Press Enter to generate your .jmap"
        fi
        printf "${NC}Generating in 3..."
        sleep 1
        printf "2..."
        sleep 1
        printf "1...\n"
        sleep 1
        printf "Pausing PAYDAY 3\n"
        kill -STOP $PID
        printf "${LBLUE}Generating .jmap...\n"
        if $DIR/Tools/jmap_dumper --engine-version 5.5 --case-preserving --all --infer-bitmasks -q -p $PID $DIR/Content/DynamicClasses/PD3.jmap
            then
                printf "${GREEN}Successfully created .jmap!\n"
            else
                printf "${RED}.jmap generation FAILED!\n"
        fi
fi
