
#include "container_view.h"
#include "renderer.h"
#include "globals.h"
#include "inventory.h"
#include "furnace.h"
#include "chest.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace containerview {
namespace {

void HueToRgb(float hue, float sat, float val, float& r, float& g, float& b) {
    hue -= std::floor(hue);
    const float sector = hue * 6.0f;
    const int idx = ((int)std::floor(sector)) % 6;
    const float frac = sector - std::floor(sector);
    const float p = val * (1.0f - sat);
    const float q = val * (1.0f - frac * sat);
    const float t = val * (1.0f - (1.0f - frac) * sat);
    switch (idx) {
    case 0: r = val; g = t; b = p; break;
    case 1: r = q; g = val; b = p; break;
    case 2: r = p; g = val; b = t; break;
    case 3: r = p; g = q; b = val; break;
    case 4: r = t; g = p; b = val; break;
    default: r = val; g = p; b = q; break;
    }
}

void PaintFurnaceGauges(Renderer& r, Pet& pt, float px0, float py0, float hs, float A) {
    furnace::State* st = furnace::Find(pt.uiFurnaceBand, pt.uiFurnaceCol, pt.uiFurnaceRow);
    if (st && st->fuelLeft > 0) {
        const int litSpan = st->fuelSpan == 0 ? 200 : st->fuelSpan;
        const float litRatio = std::clamp((float)st->fuelLeft / (float)litSpan, 0.0f, 1.0f);
        int flameHeight = (int)std::ceil(litRatio * 13.0f) + 1;
        flameHeight = std::clamp(flameHeight, 0, 14);
        if (flameHeight > 0) {
            const float dstTop = py0 + (36.0f + 14.0f - (float)flameHeight) * hs;
            const float dstBottom = py0 + (36.0f + 14.0f) * hs;
            const float srcTop = (14.0f - (float)flameHeight) / 14.0f;
            r.PushUiTex(px0 + 56.0f * hs, dstTop, px0 + 70.0f * hs, dstBottom, 0.046f,
                        Renderer::GT_FURNACE_LIT, 0.0f, srcTop, 1.0f, 1.0f, A);
        }
    }
    const float burnRatio = (st && st->cookSpan != 0 && st->cookDone != 0)
                                ? std::clamp((float)st->cookDone / (float)st->cookSpan, 0.0f, 1.0f)
                                : 0.0f;
    int arrowWidth = std::clamp((int)std::ceil(burnRatio * 24.0f), 0, 24);
    if (arrowWidth > 0) {
        r.PushUiTex(px0 + 79.0f * hs, py0 + 34.0f * hs,
                    px0 + (79.0f + (float)arrowWidth) * hs, py0 + 50.0f * hs,
                    0.046f, Renderer::GT_FURNACE_BURN, 0.0f, 0.0f,
                    (float)arrowWidth / 24.0f, 1.0f, A);
    }
}

void PaintCarriedStack(Renderer& r, Pet& pt, float hs, float A) {
    const ItemStack& held = pt.inv.carried;
    if (held.isEmpty()) return;
    r.PushItemIcon(held.item, pt.mouseCX, pt.mouseCY, 10.0f * hs, A, 0.03f);
    if (held.count == 1) return;
    char label[16];
    snprintf(label, sizeof(label), "%d", held.count);
    const float w = r.UiTextWidth(label, hs);
    r.PushUiText(label, pt.mouseCX + 9.0f * hs - w, pt.mouseCY + 1.0f * hs,
                 hs, 0.025f, A, 1.0f, 1.0f, 1.0f, true);
}

}   

void DrawSlotDecor(Renderer& r, const ItemStack& st, float boxX, float boxY, float hs, float alpha) {
    if (st.isEmpty()) return;
    if (st.count != 1) {
        char num[16];
        snprintf(num, sizeof(num), "%d", st.count);
        const float tw = r.UiTextWidth(num, hs);
        r.PushUiText(num, boxX + 17.0f * hs - tw, boxY + 9.0f * hs, hs, 0.030f, alpha,
                     1.0f, 1.0f, 1.0f, true);
    }
    const int maxDurability = st.maxDamage();
    if (maxDurability <= 0 || st.damage <= 0) return;
    const float health = std::clamp(1.0f - (float)st.damage / (float)maxDurability, 0.0f, 1.0f);
    const int fillPx = std::clamp((int)(13.0f * health), 0, 13);
    float cr, cg, cb;
    HueToRgb(health / 3.0f, 1.0f, 1.0f, cr, cg, cb);
    const float x = boxX + 2.0f * hs, y = boxY + 13.0f * hs;
    r.PushUiTexCol(x, y, x + 13.0f * hs, y + 2.0f * hs, 0.038f, Renderer::GT_WHITE,
                   0, 0, 1, 1, alpha, 0.0f, 0.0f, 0.0f);
    r.PushUiTexCol(x, y, x + (float)fillPx * hs, y + hs, 0.037f, Renderer::GT_WHITE,
                   0, 0, 1, 1, alpha, cr, cg, cb);
}

void DrawContainerPanel(Renderer& r, Pet& pt, float px0, float py0, float py1, float hs, float A) {
    pt.invPanelX = px0;
    pt.invPanelY = py0;
    pt.invRect[0] = px0 - 2.0f * hs;
    pt.invRect[1] = py0 - 2.0f * hs;
    pt.invRect[2] = px0 + 178.0f * hs;
    pt.invRect[3] = py1 + 2.0f * hs;

    if (pt.uiKind == 3) {
        
        
        const int rows = std::clamp(chest::SlotCountAt(pt.uiChestBand, pt.uiChestCol, pt.uiChestRow) / 9, 1, 6);
        const float topH = (float)(rows * 18 + 17);
        const float U = 176.0f / 256.0f;
        r.PushUiTex(px0, py0, px0 + 176.0f * hs, py0 + topH * hs, 0.048f, Renderer::GT_CHEST,
                    0.0f, 0.0f, U, topH / 256.0f, A);
        r.PushUiTex(px0, py0 + topH * hs, px0 + 176.0f * hs, py0 + (topH + 96.0f) * hs, 0.048f,
                    Renderer::GT_CHEST, 0.0f, 126.0f / 256.0f, U, 222.0f / 256.0f, A);
        r.PushUiText(rows > 3 ? "Large Chest" : "Chest", px0 + 8.0f * hs, py0 + 6.0f * hs, hs,
                     0.03f, A, 0.25f, 0.25f, 0.25f, false);
        const float invLabelY = (float)(114 + rows * 18 - 94);
        r.PushUiText("Inventory", px0 + 8.0f * hs, py0 + invLabelY * hs, hs,
                     0.03f, A, 0.25f, 0.25f, 0.25f, false);
    } else {
        const int background = (pt.uiKind == 1) ? Renderer::GT_CRAFTING : Renderer::GT_FURNACE;
        r.PushUiTex(px0, py0, px0 + 176.0f * hs, py1, 0.048f, background,
                    0.0f, 0.0f, 176.0f / 256.0f, 166.0f / 256.0f, A);
        if (pt.uiKind == 2) PaintFurnaceGauges(r, pt, px0, py0, hs, A);
    }

    InvMenuSlotPos slots[96];
    const int count = InvMenuSlotPositions(pt, slots, 96);
    for (int i = 0; i < count; ++i) {
        ItemStack* st = InvMenuStack(pt, slots[i].menuSlot);
        if (!st || st->isEmpty()) continue;
        const float cellX = px0 + (float)slots[i].x * hs;
        const float cellY = py0 + (float)slots[i].y * hs;
        r.PushItemIcon(st->item, cellX + 8.0f * hs, cellY + 8.0f * hs, 10.0f * hs, A);
        DrawSlotDecor(r, *st, cellX, cellY, hs, A);
    }
    PaintCarriedStack(r, pt, hs, A);
}

}   
