#pragma once
#include <Arduino.h>

void pulseSetup();
void pulseInject(uint32_t count);
void ledService();
uint32_t pulseTotal();
uint32_t sessionMl();
bool targetReached();

// Panggil hanya saat interupsi sedang dimatikan.
void sessionArm(uint32_t pulsesNeeded);
void sessionDisarm();
uint32_t sessionMlLocked();
bool targetReachedLocked();
