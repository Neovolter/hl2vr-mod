#pragma once

#include "interface.h"

void Menu_EarlyInit(CreateInterfaceFn engineFactory);
void Menu_RequestOpen();
void Menu_Tick();
void Menu_Hide();
void Menu_Shutdown();
