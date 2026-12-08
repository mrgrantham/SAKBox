#include <CosmicHex/Handheld/ScreenFlow.hpp>

namespace CosmicHex::Handheld {

ScreenFlow::Step ScreenFlow::on(Event event) {
  // Each screen's events, as the diagram in the header draws them
  Step step;
  const auto go = [&](Screen to) {
    step.changed = to != screen_;
    screen_ = to;
  };
  switch (screen_) {
  case Screen::Title:
    if (event == Event::Play)
      go(Screen::Setup);
    else if (event == Event::Together)
      go(Screen::Together);
    else if (event == Event::Settings)
      go(Screen::Settings);
    else if (event == Event::HowToPlay)
      go(Screen::HowToPlay);
    else if (event == Event::Quit)
      step.quit = true;
    break;
  case Screen::Setup:
  case Screen::People:
    if (event == Event::Start) {
      go(Screen::Game);
      step.startGame = true;
    } else if (event == Event::People && screen_ == Screen::Setup) {
      go(Screen::People);
    } else if (event == Event::Back) {
      go(screen_ == Screen::People ? Screen::Setup : Screen::Title);
    }
    break;
  case Screen::Game:
    if (event == Event::Pause) {
      go(Screen::Paused);
      step.holdChanged = step.holdGame = true;
    } else if (event == Event::GameWon) {
      go(Screen::Won);
    } else if (event == Event::TableEnded && networked_) {
      go(Screen::Together);
      step.stopGame = true;
    }
    break;
  case Screen::Paused:
    if (event == Event::Resume) {
      go(Screen::Game);
      step.holdChanged = true; // (holdGame false: carry on)
    } else if (event == Event::Restart && !networked_) {
      go(Screen::Game);
      step.stopGame = step.startGame = true;
      step.holdChanged = true;
    } else if (event == Event::ToTitle) {
      go(Screen::Title);
      step.stopGame = true;
      step.holdChanged = true;
    } else if (event == Event::Quit) {
      step.quit = true;
    } else if (event == Event::TableEnded && networked_) {
      go(Screen::Together);
      step.stopGame = true;
      step.holdChanged = true;
    }
    break;
  case Screen::Settings:
  case Screen::HowToPlay:
    if (event == Event::Back)
      go(Screen::Title);
    break;
  case Screen::Won:
    if (event == Event::Continue) {
      go(Screen::Title);
      step.stopGame = true;
    }
    break;
  case Screen::Together:
    if (event == Event::Host) {
      go(Screen::Lobby);
      networked_ = true;
    } else if (event == Event::Join) {
      go(Screen::Join);
    } else if (event == Event::Back) {
      go(Screen::Title);
    }
    break;
  case Screen::Join:
    if (event == Event::Joined) {
      go(Screen::Lobby);
      networked_ = true;
    } else if (event == Event::Back || event == Event::TableEnded) {
      go(Screen::Together);
      step.leaveTable = true; // (or its bridge left, when it ended by itself)
    }
    break;
  case Screen::Lobby:
    if (event == Event::TableStarted) {
      go(Screen::Game);
      step.startGame = true;
    } else if (event == Event::Back || event == Event::TableEnded) {
      go(Screen::Together);
      step.leaveTable = true; // (or its bridge left, when it ended by itself)
    }
    break;
  }
  // (back at the title, or choosing again: no table between devices)
  if (screen_ == Screen::Title || screen_ == Screen::Together || screen_ == Screen::Join)
    networked_ = false;
  return step;
}

} // namespace CosmicHex::Handheld
