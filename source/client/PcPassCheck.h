#pragma once
namespace MyClientPcPass {
void Start();     // begins checking on a thread of its own (files and DPAPI stay off the game's threads)
bool Allowed();   // the HUD's commands are taken only while this PC has a pass (PcPass.h)
}
