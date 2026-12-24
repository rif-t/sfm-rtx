# CMake generated Testfile for 
# Source directory: C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests
# Build directory: C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/build-x86/tests
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("test_core" "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/build-x86/tests/test_core.exe")
set_tests_properties("test_core" PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests/CMakeLists.txt;4;add_test;C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests/CMakeLists.txt;0;")
add_test("test_e2e" "C:/Users/Admin/AppData/Local/Programs/Python/Python315/python.exe" "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests/test_e2e.py" "--dist" "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/build-x86/dist" "--fixtures" "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/build-x86/tests" "--work" "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/build-x86/tests/e2e_work")
set_tests_properties("test_e2e" PROPERTIES  _BACKTRACE_TRIPLES "C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests/CMakeLists.txt;38;add_test;C:/Users/Admin/.gemini/antigravity/scratch/sfm-native-loader/tests/CMakeLists.txt;0;")
