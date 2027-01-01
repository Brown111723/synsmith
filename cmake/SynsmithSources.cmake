# Synsmith's sources, for a project that builds it in (Tracksmith). Set SYNSMITH_DIR first.
# The parent provides JUCE and Rigsmith (its own copy, so there is one).
set(SYNSMITH_CORE_SOURCES
    ${SYNSMITH_DIR}/Source/Synsmith.cpp
    ${SYNSMITH_DIR}/Source/Hand.cpp
    ${SYNSMITH_DIR}/Source/SynsmithDice.cpp
    ${SYNSMITH_DIR}/Source/SynsmithMatch.cpp
    ${SYNSMITH_DIR}/Source/SynsmithLayers.cpp
    ${SYNSMITH_DIR}/Source/Library.cpp
    ${SYNSMITH_DIR}/Source/Tags.cpp
    ${SYNSMITH_DIR}/Source/Patches.cpp
    ${SYNSMITH_DIR}/Source/Patches2.cpp
    ${SYNSMITH_DIR}/Source/Patches3.cpp)
set(SYNSMITH_GUI_SOURCES
    ${SYNSMITH_DIR}/Source/SynsmithEditor.cpp
    ${SYNSMITH_DIR}/Source/Ui.cpp
    ${SYNSMITH_DIR}/Source/HandPanel.cpp
    ${SYNSMITH_DIR}/Source/ObjectPanel.cpp
    ${SYNSMITH_DIR}/Source/SoundPage.cpp
    ${SYNSMITH_DIR}/Source/MotionPages.cpp
    ${SYNSMITH_DIR}/Source/MasterParts.cpp
    ${SYNSMITH_DIR}/Source/EffectsPage.cpp)
set(SYNSMITH_INCLUDE_DIRS ${SYNSMITH_DIR}/Source)
