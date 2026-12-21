# Build the clock simulator on macOS (Xcode command line tools) or Linux.
CORE = ../lib/ClockCore/src
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -I$(CORE)
SRC = sim.cpp $(CORE)/ClockFace.cpp $(CORE)/Seasons.cpp $(CORE)/Music.cpp $(CORE)/Songs.cpp \
      $(CORE)/VoiceDetector.cpp $(CORE)/EchoCanceller.cpp

clocksim: $(SRC) $(wildcard $(CORE)/*.h) png_writer.h gif_writer.h
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) -lz

clean:
	rm -f clocksim *.png *.wav *.gif
