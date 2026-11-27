# Compila o núcleo C++ (pasta engine/ na raiz do repositório) como libmotorgrafico.so.
cmake_minimum_required(VERSION 3.18)
project(motorgrafico_android CXX)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../../../engine ${CMAKE_CURRENT_BINARY_DIR}/engine)
