#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the GameTank in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the GameTank"
GREETING = "GTCONTROL"
ROMS = "gametank"
ROM_DIRECTORY = "/software/gametank"
HAS = "try turbo sound network profile load joy"
REGISTERS = [ "A","X","Y","S","P","PC" ]
FLAGS = ("P","NV-BDIZC")
JOYSTICK = { "left":1,"right":2,"up":4,"down":8,"a":16,"b":32,"c":64,"start":128 }
START_DIRECTORY = "/software/gametank"

@Command("cart [name | -]","what cartridge is in, and its bank, or change it","media",(0,1))
def Cart(link,storage,words,args):
    bank,name = (link.Command("CART",*[ Given(w) for w in words ],timeout = 60) + " ").split(" ")[:2]
    ShowIn("cartridge",Text(name) + ", bank " + bank if name else "")

@Command("start <file>","put in a cartridge that is on the storage, and start it","media",(1,1))
def Start(link,storage,words,args):
    link.Command("CART",Name(words[0]),timeout = 60)

@Command("regs [sound | reg=value ...]","show the registers (sound : the sound CPU's), or change them (A X Y S P PC)","memory",(0,MANY))
def Registers(link,storage,words,args):
    if words != [ "sound" ]: SetRegisters(link,words)
    ShowRegisters(link,link.Command("REGS",*([ "1" ] if words == [ "sound" ] else [])).split())
