/**
 * @file db_api.h
 * @brief Public data-access API for SchoolMoney backend (PostgreSQL via libpq).
 *
 * Declares all database functions for user management, wallet & payments,
 * children CRUD, parent-managed classes (owner + treasurer, Teams-like model), collections,
 * reporting, chat, and account administration (the administrator has no access to classes,
 * collections, reports or bank accounts).
 */
#ifndef SCHOOLMONEY_DB_API_H
#define SCHOOLMONEY_DB_API_H

#include <cjson/cJSON.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DB_API_OK = 0,
    DB_API_ERR_CONNECTION,
    DB_API_ERR_QUERY,
    DB_API_ERR_NOT_FOUND,
    DB_API_ERR_BAD_INPUT,
    DB_API_ERR_UNAUTHORIZED,
    DB_API_ERR_FORBIDDEN
} db_api_status;

extern db_api_status db_api_errno;
const char *db_api_last_error(void);

/* Database lifecycle */
bool db_api_init(void);

/* Session management */
char *db_api_get_user_uuid_for_session(const char *token, bool touch);
bool db_api_create_session(const char *user_uuid, const char *token, int max_age_seconds);
bool db_api_delete_session(const char *token);

/* Auth & User */
cJSON *db_api_register_user(const char *email, const char *password, const char *name, const char *surname, const char *phone, const char *avatar_url, const char *external_iban);
cJSON *db_api_login_user(const char *email, const char *password);
cJSON *db_api_get_user(const char *user_uuid);
cJSON *db_api_update_user(const char *user_uuid, const char *name, const char *surname, const char *phone, const char *avatar_url, const char *external_iban);
bool db_api_is_admin(const char *user_uuid);
bool db_api_is_treasurer_of_class(const char *user_uuid, const char *class_uuid);
bool db_api_is_user_blocked(const char *user_uuid);

/* Wallet & Transactions (Rachunki) */
cJSON *db_api_get_wallet(const char *user_uuid);
cJSON *db_api_wallet_topup(const char *user_uuid, double amount);
cJSON *db_api_wallet_external_transfer(const char *user_uuid, double amount, const char *dest_iban);

/* Children (Dzieci) */
cJSON *db_api_get_children_for_parent(const char *parent_uuid);
cJSON *db_api_add_child(const char *parent_uuid, const char *first_name, const char *last_name, const char *avatar_url, const char *birth_date);
cJSON *db_api_get_child(const char *child_uuid);
cJSON *db_api_update_child(const char *child_uuid, const char *parent_uuid, const char *first_name, const char *last_name, const char *avatar_url, const char *birth_date);
bool db_api_delete_child(const char *child_uuid, const char *parent_uuid);
cJSON *db_api_join_class_by_code(const char *child_uuid, const char *access_code);

/* Classes (Klasy) - created and owned by parents (Teams-like model) */

/** @brief Classes the user owns (created), manages as treasurer, or has an approved child in. */
cJSON *db_api_get_classes_for_user(const char *user_uuid);
/**
 * @brief Creates a class owned by @p creator_uuid.
 * @param creator_is_treasurer when true the creator is appointed treasurer immediately;
 *        otherwise the class starts without a treasurer and the owner appoints one later.
 * @param access_code optional; a random unique code is generated when empty.
 */
cJSON *db_api_create_class(const char *creator_uuid, bool creator_is_treasurer, const char *name, const char *school_name, const char *description, const char *access_code);
/** @brief Class details; is_owner / is_treasurer flags are computed for @p viewer_uuid. */
cJSON *db_api_get_class(const char *class_uuid, const char *viewer_uuid);
/** @brief Edits a class; allowed for the class owner or its treasurer. */
cJSON *db_api_update_class(const char *class_uuid, const char *editor_uuid, const char *name, const char *school_name, const char *description, const char *access_code);
/**
 * @brief Appoints the class treasurer. Only the owner (creator) may call it; the new treasurer must be
 *        the owner or a parent of an approved child of the class (never an administrator or a blocked user).
 *        Open collections are transferred to the new treasurer and the 'treasurer' role is kept in sync.
 */
cJSON *db_api_set_class_treasurer(const char *class_uuid, const char *owner_uuid, const char *new_treasurer_uuid);
/** @brief True when @p user_uuid created (owns) the class. */
bool db_api_is_class_owner(const char *user_uuid, const char *class_uuid);
cJSON *db_api_get_class_children(const char *class_uuid);
bool db_api_approve_child_in_class(const char *class_uuid, const char *child_uuid);
bool db_api_reject_child_in_class(const char *class_uuid, const char *child_uuid);
bool db_api_unenroll_child_from_class(const char *class_uuid, const char *child_uuid);

/* Collections (Zbiórki) */
cJSON *db_api_get_collections(const char *class_uuid, const char *status, const char *member_uuid);
bool db_api_is_class_member(const char *user_uuid, const char *class_uuid);
bool db_api_can_view_collection(const char *user_uuid, const char *collection_uuid);
bool db_api_can_view_child(const char *user_uuid, const char *child_uuid);
/** @brief People the user may message: class members/owners/treasurers and admins (admin: every user). */
cJSON *db_api_get_chat_contacts(const char *user_uuid, bool is_admin);
cJSON *db_api_create_collection(const char *author_uuid, const char *class_uuid, const char *title, const char *description, const char *logo_url, double amount_per_child, const char *start_date, const char *end_date);
cJSON *db_api_get_collection(const char *collection_uuid);
cJSON *db_api_update_collection(const char *collection_uuid, const char *author_uuid, const char *title, const char *description, const char *logo_url, double amount_per_child, const char *start_date, const char *end_date);
cJSON *db_api_pay_collection(const char *payer_uuid, const char *collection_uuid, const char *child_uuid, double amount);
cJSON *db_api_refund_payment(const char *payer_uuid, const char *payment_uuid);
cJSON *db_api_collection_payout(const char *treasurer_uuid, const char *collection_uuid, double amount, const char *description);
cJSON *db_api_collection_deposit_back(const char *treasurer_uuid, const char *collection_uuid, double amount, const char *description);
cJSON *db_api_close_collection(const char *treasurer_uuid, const char *collection_uuid);
cJSON *db_api_get_collection_audit(const char *collection_uuid);
cJSON *db_api_get_collection_invoices(const char *collection_uuid);

/* Reports (Raportowanie) */
cJSON *db_api_report_collection(const char *collection_uuid);
cJSON *db_api_report_child(const char *child_uuid);
cJSON *db_api_report_class(const char *class_uuid);

/* Chat */
cJSON *db_api_get_class_chat(const char *class_uuid, int limit);
cJSON *db_api_add_class_chat_message(const char *sender_uuid, const char *class_uuid, const char *message);
cJSON *db_api_get_direct_chat_threads(const char *user_uuid);
cJSON *db_api_get_direct_chat(const char *user_uuid, const char *other_uuid, int limit);
cJSON *db_api_add_direct_chat_message(const char *sender_uuid, const char *recipient_uuid, const char *message);

/* Admin Panel - account administration only (no classes, treasurers, collections, reports or bank data) */

/** @brief All accounts (name, e-mail, phone, roles without 'treasurer', block status). */
cJSON *db_api_admin_get_users(void);
/** @brief Blocks or unblocks an account; blocking also deletes its sessions. */
cJSON *db_api_admin_toggle_block_user(const char *user_uuid);

#ifdef __cplusplus
}
#endif

#endif /* SCHOOLMONEY_DB_API_H */
