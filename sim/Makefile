# Build the clock simulator on macOS (Xcode command line tools) or Linux.
CORE = ../lib/ClockCore/src
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -I$(CORE)
SRC = sim.cpp $(CORE)/ClockFace.cpp $(CORE)/Melody.cpp $(CORE)/VoiceDetector.cpp $(CORE)/Seasons.cpp

clocksim: $(SRC) $(wildcard $(CORE)/*.h) png_writer.h
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) -lz

clean:
	rm -f clocksim *.png *.wav
