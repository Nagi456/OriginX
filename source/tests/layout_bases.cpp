// Compiled by tools/build_client.py with clang's record-layout dump (not linked): for each class pair in
// BASE_OFFSETS there, the base must sit at the offset named there (0 unless a table row is named), because MyClient
// calls the base's virtual functions (or reads its fields) at that address of the derived object.
#include "mc/deps/core/threading/IAsyncResult.h"
#include "mc/world/level/BlockSource.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/world/level/Level.h"
#include "mc/options/option_types/InputModeBoolOption.h"
#include "mc/options/option_types/IntOption.h"

void LayOut(Bedrock::Threading::IAsyncResult<void>* async, BlockSource* region, ScreenContext* screen, ClientInstance* client,
            Level* level, IntOption* option, InputModeBoolOption* perDevice)
{
    (void)sizeof(*async);
    (void)sizeof(*region);
    (void)sizeof(*screen);
    (void)sizeof(*client);
    (void)sizeof(*level);
    (void)sizeof(*option);
    (void)sizeof(*perDevice);
}
