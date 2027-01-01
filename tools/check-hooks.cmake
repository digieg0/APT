file(STRINGS "${MOD_DLL}" hooks REGEX "GEODE_MODIFY_NAME")
foreach(method IN ITEMS PlayLayer::setupHasCompleted GJBaseGameLayer::update
                        GJBaseGameLayer::getModifiedDelta GJBaseGameLayer::processCommands
                        GJBaseGameLayer::processQueuedButtons)
    string(FIND "${hooks}" "${method} " index)
    if(index EQUAL -1)
        message(FATAL_ERROR "Missing Geode hook ${method} in ${MOD_DLL}. Rebuild with clang-cl.")
    endif()
endforeach()
