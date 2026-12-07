/****************************************************************************
 * libwiigui
 * WiiBrowser
 *
 * Tantric 2009
 * modified by gave92
 *
 * gui_tooltip.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "gui.h"

static GuiImageData *tooltipLeft = NULL;
static GuiImageData *tooltipTile = NULL;
static GuiImageData *tooltipRight = NULL;

/**
 * Constructor for the GuiTooltip class.
 */
GuiTooltip::GuiTooltip(const char *t)
{
	if(tooltipLeft == NULL)
	{
		tooltipLeft = new GuiImageData(tooltip_left_png);
		tooltipTile = new GuiImageData(tooltip_tile_png);
		tooltipRight = new GuiImageData(tooltip_right_png);
	}

	leftImage.SetImage(tooltipLeft);
	tileImage.SetImage(tooltipTile);
	rightImage.SetImage(tooltipRight);

	height = leftImage.GetHeight();
    offsetHr = 0;
	offsetVr = -50;

	text = NULL;
	origtext = NULL;
	timeout = 0;

	if(t)
		SetText(t);

    this->SetAlignment(ALIGN_CENTRE,ALIGN_TOP);
    this->EffectFinished.connect(this, &GuiTooltip::OnEffectFinished);

	leftImage.SetParent(this);
	tileImage.SetParent(this);
	rightImage.SetParent(this);
	if(text)
		text->SetParent(this);

	time1 = time2 = 0;
	time3 = time4 = 0;
}

/*
 * Destructor for the GuiTooltip class.
 */
GuiTooltip::~GuiTooltip()
{
	if(text)
		delete text;
    if(origtext)
		delete[] origtext;
}

void GuiTooltip::CleanupSharedImages()
{
	delete tooltipLeft; tooltipLeft = NULL;
	delete tooltipTile; tooltipTile = NULL;
	delete tooltipRight; tooltipRight = NULL;
}

float GuiTooltip::GetScale()
{
	return (xscale * scaleDyn);
}

/* !Sets the text of the GuiTooltip element
 * !\param t Text
 */
void GuiTooltip::SetText(const char * t)
{
	if(text)
	{
		delete text;
		text = NULL;
	}

	if(!t)
		return;

	text = new GuiText(t, 20, (GXColor){0, 0, 0, 255});
	text->SetMaxWidth(250);
	text->SetParent(this);
	text->SetPosition(offsetHr, offsetVr);
    text->SetScroll(SCROLL_HORIZONTAL);

	int bound = text->GetTextWidth() < text->GetMaxWidth() ? text->GetTextWidth() : text->GetMaxWidth();
	int tileW = tileImage.GetWidth();
	int tile = tileW > 0 ? (int)(((float)bound / (float)tileW) + 1) : 0;

	if(tile < 0)
		tile = 0;

	leftImage.SetPosition(offsetHr, offsetVr);
	tileImage.SetPosition(leftImage.GetWidth() + offsetHr, offsetVr);
	tileImage.SetTile(tile);
	rightImage.SetPosition(leftImage.GetWidth() + tile * tileW + offsetHr, offsetVr);
	width = leftImage.GetWidth() + tile * tileW + rightImage.GetWidth();
}

void GuiTooltip::SetOffset(int hOff, int vOff)
{
    offsetHr = hOff;
    offsetVr = vOff;
    if(text)
        text->SetPosition(offsetHr, offsetVr);

	int tileW = tileImage.GetWidth();
	int tile = (text && tileW > 0) ? (int)(((float)text->GetTextWidth() / (float)tileW) + 1) : 0;
	if(tile < 0)
		tile = 0;

    leftImage.SetPosition(offsetHr, offsetVr);
	tileImage.SetPosition(leftImage.GetWidth() + offsetHr, offsetVr);
	rightImage.SetPosition(leftImage.GetWidth() + tile * tileW + offsetHr, offsetVr);
}

void GuiTooltip::ResetText()
{
	if(!text)
		return;
	text->ResetText();

	int tileW = tileImage.GetWidth();
	int tile = tileW > 0 ? (int)(((float)text->GetTextWidth() / (float)tileW) + 1) : 0;

	if(tile < 0)
		tile = 0;

	tileImage.SetTile(tile);
	rightImage.SetPosition(leftImage.GetWidth() + tile * tileW, 0);
	width = leftImage.GetWidth() + tile * tileW + rightImage.GetWidth();
}

void GuiTooltip::OnEffectFinished(GuiElement *e)
{
    (void)e;
    if(!origtext || !text)
        return;

    if(this->GetAlpha() == 0)
    {
        text->SetText(origtext);
        if(this->GetParent())
            this->GetParent()->ResetState();
    }
}

void GuiTooltip::SetTimeout(const char *replace, int sec)
{
    if(!text)
        return;

    if(!replace)
        replace = text->GetText();

    if(origtext)
		delete[] origtext;

    origtext = new char [strlen(text->GetText())+1];
    strcpy(origtext, text->GetText());
    text->SetText(replace);

    time(&time3);
    timeout = sec;
    SetEffect(EFFECT_FADE, 20);

    if(this->GetParent())
        this->GetParent()->SetState(STATE_HIGHLIGHTED);
}

/*
 * Draws the tooltip
 */
void GuiTooltip::DrawTooltip()
{
	if(!text || !this->IsVisible() || !parentElement)
		return;

    if(timeout)
    {
        time(&time4);

        if(difftime(time4, time3) >= (float)timeout)
        {
            SetEffect(EFFECT_FADE, -20);
            timeout = 0;
        }
        else goto draw;
    }

	if(parentElement->GetState() == STATE_SELECTED)
	{
		if (time2 == 0)
		{
			time(&time1);
			time2 = time1;
		}
		if(time1 != 0)
			time(&time1);

		if(time1 == 0 || difftime(time1, time2) >= 1.0)
		{
			if(time1 != 0 && !timeout)
				SetEffect(EFFECT_FADE, 20);
			time1 = 0;
			goto draw;
		}
	}
	else
	{
		if(time2 != 0 && time1 == 0 && !timeout)
			SetEffect(EFFECT_FADE, -20);
		time2 = 0;
	}

	if(GetEffect())
	{
		draw:
		leftImage.Draw();
		tileImage.Draw();
		rightImage.Draw();
		text->Draw();
	}

	this->UpdateEffects();
}
