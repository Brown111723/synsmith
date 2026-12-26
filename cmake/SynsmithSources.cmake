# Synsmith's sources, for a project that builds it in (Tracksmith). Set SYNSMITH_DIR first.
# The parent provides JUCE and Rigsmith (its own copy, so there is one).
set(SYNSMITH_CORE_SOURCES
    ${SYNSMITH_DIR}/Source/Synsmith.cpp
    ${SYNSMITH_DIR}/Source/SynsmithDice.cpp
    ${SYNSMITH_DIR}/Source/SynsmithLayers.cpp)
set(SYNSMITH_GUI_SOURCES
    ${SYNSMITH_DIR}/Source/SynsmithEditor.cpp)
set(SYNSMITH_INCLUDE_DIRS ${SYNSMITH_DIR}/Source)
