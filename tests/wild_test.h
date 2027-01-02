#pragma once

// The wild battle tests' shared helpers and cases, split over wild*_test.cpp (one executable).

#include <cstdint>

#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

// The tile behaviours the synthetic world uses.
constexpr std::uint8_t grass = 0x02, water = 0x10, plain = 0x00;

// Each is described where it is defined.
formats::move::Move mv(std::uint8_t power);
wild::World world();
Battler member(std::uint16_t attack, std::uint16_t hp);
std::uint32_t bucket(std::uint16_t v);
std::uint32_t seedWhere(bool pass);
wild::State walker(std::uint32_t seed);
void repel();
void pokeRadar();
void tiles();
void meeting();
void sweetScent();
int fight(wild::State &s, const wild::World &w);
void turnsAndReturn();
void learnsFifth();
void trainers();
void roared();
void fishes();
void respawns();
void saveAndLoad();
void marsh();
void catching();
void healingItems();
void moveSurvey();
void itemPockets();
void playTime();
void terrains();
void doubles();
void passedIn();
void multis();
void wildPair();
void scripted();
void giratinaOrigin();
void gifts();
void eggs();
