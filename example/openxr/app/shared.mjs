// The memory that both threads know: the numbers of xr.cpp
export const SLOTS = 3, BOX = 16, JOINTS = 26;
export const VIEW = 11, HAND = 11, HAND_JOINTS = 1 + JOINTS * 4;
export const TIME_AT = 0, LOAD_AT = 2, VIEWS_AT = 3, HANDS_AT = VIEWS_AT + 2 * VIEW, JOINTS_AT = HANDS_AT + 2 * HAND, QUESTION = JOINTS_AT + 2 * HAND_JOINTS;
export const COLUMNS = ['step', 'mode', 'load', 'frame', 'display_time', 'period', 'woke', 'located', 'submitted', 'js_ms', 'waited_ms', 'cpu_ms', 'gpu_ms', 'fresh', 'moved_deg', 'wrong_deg', 'wrong_mm'];
