#include "builddefines.h"

#include <stdio.h>
#include <stdarg.h>
#include <vector>

#include "sgp.h"
#include "CraftInfo.h"
#include "Items.h"
#include "Item Types.h"
#include "overhead.h"
#include "message.h"
#include "text.h"
#include "Font Control.h"

// MVP: craft recipes viewer (text output)

CraftInfo::CraftInfo( UINT16 usItemIndex )
{
	m_usItemIndex = usItemIndex;

	// sevenfm_AI: guard out-of-range item index before collecting recipes or printing
	if ( m_usItemIndex >= MAXITEMS )
	{
		return;
	}

	CollectMergeRecipes();
	CollectComboMergeRecipes();
	CollectTransformationRecipes();
}

void CraftInfo::CollectMergeRecipes( void )
{
	for ( UINT16 i = 0; i <= MAXITEMS; i++ )
	{
		UINT16 usIngredient1 = Merge[i][0];
		UINT16 usIngredient2 = Merge[i][1];
		UINT16 usResult1 = Merge[i][2];
		UINT16 usResult2 = Merge[i][3];

		BOOLEAN fIsReactant = ( usIngredient1 == m_usItemIndex );
		BOOLEAN fIsTarget = ( usIngredient1 != m_usItemIndex && usIngredient2 == m_usItemIndex );

		if ( !fIsReactant && !fIsTarget )
		{
			// this item is one of the results: "can be crafted from A + B"
			if ( (usResult1 == m_usItemIndex || usResult2 == m_usItemIndex) &&
				ItemIsLegal( usIngredient1, TRUE ) && ItemIsLegal( usIngredient2, TRUE ) )
			{
				CraftRecipe recipe;
				recipe.ingredients.push_back( usIngredient1 );
				recipe.ingredients.push_back( usIngredient2 );
				recipe.usResult = m_usItemIndex;
				m_recipes.push_back( recipe );
			}
			continue;
		}

		if ( !ItemIsLegal( usIngredient1, TRUE ) || !ItemIsLegal( usIngredient2, TRUE ) )
		{
			continue;
		}

		BOOLEAN fResult1 = ItemIsLegal( usResult1, TRUE );
		BOOLEAN fResult2 = ItemIsLegal( usResult2, TRUE ) && usResult2 != usResult1;
		if ( !fResult1 && !fResult2 )
		{
			continue;
		}

		if ( fResult1 )
		{
			CraftRecipe recipe;
			recipe.ingredients.push_back( usIngredient1 );
			recipe.ingredients.push_back( usIngredient2 );
			recipe.usResult = usResult1;
			m_recipes.push_back( recipe );
		}
		if ( fResult2 )
		{
			CraftRecipe recipe;
			recipe.ingredients.push_back( usIngredient1 );
			recipe.ingredients.push_back( usIngredient2 );
			recipe.usResult = usResult2;
			m_recipes.push_back( recipe );
		}
	}
}

void CraftInfo::CollectComboMergeRecipes( void )
{
	for ( UINT16 i = 0; i <= MAXITEMS; i++ )
	{
		if ( !ItemIsLegal( AttachmentComboMerge[i].usItem, TRUE ) || !ItemIsLegal( AttachmentComboMerge[i].usResult, TRUE ) )
		{
			continue;
		}

		// sevenfm_AI: match base item, result item, or any attachment ingredient
		BOOLEAN fRelated = ( AttachmentComboMerge[i].usItem == m_usItemIndex || AttachmentComboMerge[i].usResult == m_usItemIndex );
		if ( !fRelated )
		{
			for ( UINT16 a = 0; a < MAX_DEFAULT_ATTACHMENTS; a++ )
			{
				if ( AttachmentComboMerge[i].usAttachment[a] == m_usItemIndex )
				{
					fRelated = TRUE;
					break;
				}
			}
		}
		if ( !fRelated )
		{
			continue;
		}

		// sevenfm_AI: collect all valid attachments without truncating at 2
		CraftRecipe recipe;
		recipe.ingredients.push_back( AttachmentComboMerge[i].usItem );
		recipe.usResult = AttachmentComboMerge[i].usResult;

		for ( UINT16 a = 0; a < MAX_DEFAULT_ATTACHMENTS; a++ )
		{
			UINT16 usAttachment = AttachmentComboMerge[i].usAttachment[a];
			if ( usAttachment == NOTHING || usAttachment == 0 || !ItemIsLegal( usAttachment, TRUE ) )
			{
				continue;
			}
			recipe.ingredients.push_back( usAttachment );
		}

		if ( recipe.ingredients.size() >= 2 )
		{
			m_recipes.push_back( recipe );
		}
	}
}

void CraftInfo::CollectTransformationRecipes( void )
{
	for ( INT32 x = 0; x <= MAXITEMS; x++ )
	{
		if ( Transform[x].usItem == (UINT16)-1 )
		{
			break;
		}
		if ( !ItemIsLegal( Transform[x].usItem, TRUE ) )
		{
			continue;
		}

		// sevenfm_AI: match both source-side and result-side transformation recipes
		for ( INT32 r = 0; r < MAX_NUM_TRANSFORMATION_RESULTS; r++ )
		{
			UINT16 usRes = Transform[x].usResult[r];
			if ( usRes == 0 || !ItemIsLegal( usRes, TRUE ) )
			{
				continue;
			}

			if ( Transform[x].usItem == m_usItemIndex || usRes == m_usItemIndex )
			{
				CraftRecipe recipe;
				recipe.ingredients.push_back( Transform[x].usItem );
				recipe.usResult = usRes;
				m_recipes.push_back( recipe );
			}
		}
	}
}

void CraftInfo::Print( void ) const
{
	// sevenfm_AI: validate item index before indexing ItemNames[]
	if ( m_usItemIndex >= MAXITEMS )
	{
		return;
	}

	ScreenMsg( FONT_MCOLOR_WHITE, MSG_INTERFACE, gzCraftInfoMessage[CRAFTINFO_HEADER], ItemNames[m_usItemIndex], m_usItemIndex );

	if ( m_recipes.empty() )
	{
		ScreenMsg( FONT_MCOLOR_LTYELLOW, MSG_INTERFACE, gzCraftInfoMessage[CRAFTINFO_NONE] );
		return;
	}

	for ( std::vector<CraftRecipe>::const_iterator it = m_recipes.begin(); it != m_recipes.end(); ++it )
	{
		if ( it->ingredients.empty() || it->usResult >= MAXITEMS )
		{
			continue;
		}

		if ( it->ingredients.size() == 1 )
		{
			if ( it->ingredients[0] < MAXITEMS )
			{
				ScreenMsg( FONT_ORANGE, MSG_INTERFACE, gzCraftInfoMessage[CRAFTINFO_CREATED_FROM], ItemNames[it->ingredients[0]], ItemNames[it->usResult] );
			}
		}
		else if ( it->ingredients.size() == 2 )
		{
			if ( it->ingredients[0] < MAXITEMS && it->ingredients[1] < MAXITEMS )
			{
				ScreenMsg( FONT_ORANGE, MSG_INTERFACE, gzCraftInfoMessage[CRAFTINFO_USED_FOR], ItemNames[it->ingredients[0]], ItemNames[it->ingredients[1]], ItemNames[it->usResult] );
			}
		}
		else
		{
			// sevenfm_AI: dynamically join all 3+ ingredients safely without buffer overflow
			CHAR16 zIngredients[512];
			zIngredients[0] = L'\0';
			const size_t cap = sizeof( zIngredients ) / sizeof( zIngredients[0] );

			for ( size_t k = 0; k < it->ingredients.size(); ++k )
			{
				if ( it->ingredients[k] >= MAXITEMS )
					continue;

				size_t curLen = wcslen( zIngredients );
				if ( k > 0 && curLen + 3 < cap )
				{
					wcsncat( zIngredients, L" + ", cap - 1 - curLen );
					curLen = wcslen( zIngredients );
				}
				if ( curLen + 1 < cap )
				{
					wcsncat( zIngredients, ItemNames[it->ingredients[k]], cap - 1 - curLen );
				}
			}

			ScreenMsg( FONT_ORANGE, MSG_INTERFACE, gzCraftInfoMessage[CRAFTINFO_CAN_BE_CRAFTED_FROM], zIngredients, ItemNames[it->usResult] );
		}
	}
}

void ShowItemCraftInfo( UINT16 usItemIndex )
{
	CraftInfo info( usItemIndex );
	info.Print();
}
