/*
 * Default _math = 0: CRT skips opening IEEE libs (light host / hello-dos).
 * Float programs define short _math = 1 instead of linking this object.
 */
short _math = 0;
