#ifndef MATRIXIMAGEDISPLAYMETRICS_H
#define MATRIXIMAGEDISPLAYMETRICS_H

#include <QtGlobal>

// Target width of a Matrix image preview in the chat history. The HTML
// generator and the message-style document decorator must share this value:
// the decorator rewrites inline image formats when a resource arrives, so a
// divergent constant there silently restores the old size.
constexpr int MATRIX_IMAGE_DISPLAY_WIDTH = 300;

#endif // MATRIXIMAGEDISPLAYMETRICS_H
