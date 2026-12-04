cmake_minimum_required (VERSION 3.20)

project("Project_New_Reign_Nemesis" LANGUAGES CXX)

include(CTest)

add_subdirectory("Nemesis_App")
add_subdirectory("Nemesis_Core_Engine")
add_subdirectory("Nemesis_Havok")
add_subdirectory("Nemesis_PatchExtractor")
