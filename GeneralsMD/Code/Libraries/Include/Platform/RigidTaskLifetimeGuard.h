#pragma once
#include <cstdint>
// Every queued task retains its mesh. Require a non-task reference to remain
// after the complete run, preserving destructor timing at each original task.
namespace RigidTaskLifetimeGuard {
template<class Mesh> struct Counter {
 const Mesh *Meshes[512]={};unsigned Occurrences[512]={};
 bool Append(const Mesh *mesh,unsigned references) {
  unsigned at=(reinterpret_cast<std::uintptr_t>(mesh)>>4)&511;
  while(Meshes[at] && Meshes[at]!=mesh)at=(at+1)&511;
  if(!Meshes[at])Meshes[at]=mesh;
  return ++Occurrences[at]<references;
 }
};
}
