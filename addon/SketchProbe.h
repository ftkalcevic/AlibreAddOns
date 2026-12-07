// SketchProbe.h : a temporary command that finds out what Alibre 27.0.1 lets an
// add-on read from and write to sketches, for Copy Sketch.
//
// It logs every sketch in the session (figures, constraints, dimensions, and
// what the constraint and dimension objects offer through IDispatch), then, if
// the session has a sketch named "ProbeTarget", adds figures, constraints and
// dimensions to it and logs what happened. Remove it once Copy Sketch is built.

#pragma once

void RunSketchProbe(BSTR sessionIdentifier);
