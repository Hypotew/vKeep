#pragma once

#include <string>

// Path of the first usable real webcam, or an empty string if there is none.
// Does not start capturing: the camera light stays off.
std::string find_camera();
