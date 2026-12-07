// SchoolMoney Frontend TypeScript Types

export interface User {
  id: string;
  email: string;
  name: string;
  surname: string;
  phone?: string;
  avatar_url?: string;
  /** Virtual SchoolMoney account; empty for the administrator (no bank accounts). */
  iban: string;
  balance: number;
  external_iban?: string;
  is_blocked: boolean;
  roles: string[];
}

export interface WalletTransaction {
  id: string;
  collection_id?: string;
  type: 'topup' | 'collection_payment' | 'collection_refund' | 'collection_withdrawal' | 'collection_deposit_back' | 'external_transfer';
  amount: number;
  source_iban?: string;
  destination_iban?: string;
  description?: string;
  created_at: string;
}

export interface Wallet {
  iban: string;
  balance: number;
  external_iban?: string;
  transactions: WalletTransaction[];
}

export interface ChildClassRef {
  class_id: string;
  class_name: string;
  status: 'pending' | 'approved' | 'rejected' | 'withdrawn';
}

export interface Child {
  id: string;
  parent_id?: string;
  first_name: string;
  last_name: string;
  avatar_url?: string;
  birth_date: string;
  classes?: ChildClassRef[];
}

export interface ClassChild {
  child_id: string;
  first_name: string;
  last_name: string;
  avatar_url?: string;
  birth_date: string;
  status: 'pending' | 'approved' | 'rejected' | 'withdrawn';
  joined_at: string;
  parent_id: string;
  parent_name: string;
  parent_email: string;
  parent_phone?: string;
}

export interface SchoolClass {
  id: string;
  name: string;
  school_name?: string;
  description?: string;
  access_code: string;
  /** Empty when the class owner has not appointed a treasurer yet. */
  treasurer_id: string;
  treasurer_name?: string;
  treasurer_email?: string;
  treasurer_phone?: string;
  /** Parent who created (owns) the class and appoints its treasurer. */
  created_by?: string;
  owner_name?: string;
  is_treasurer?: boolean;
  is_owner?: boolean;
  approved_children_count?: number;
  pending_children_count?: number;
}

export interface ChildPaymentStatus {
  child_id: string;
  first_name: string;
  last_name: string;
  avatar_url?: string;
  parent_id: string;
  parent_name: string;
  total_paid: number;
  is_fully_paid: boolean;
}

export interface Collection {
  id: string;
  class_id: string;
  class_name?: string;
  author_id: string;
  author_name?: string;
  title: string;
  description?: string;
  logo_url?: string;
  amount_per_child: number;
  start_date: string;
  end_date: string;
  iban: string;
  balance: number;
  is_closed: boolean;
  total_collected?: number;
  paying_children_count?: number;
  total_children_in_class?: number;
  children_status?: ChildPaymentStatus[];
}

export interface CollectionInvoice {
  id: string;
  title: string;
  amount: number;
  file_url?: string;
  created_at: string;
  uploader_name?: string;
}

export interface AuditPayment {
  payment_id: string;
  payer_name: string;
  child_name: string;
  child_parent_id?: string;
  amount: number;
  paid_at: string;
  status: string;
}

export interface AuditPayout {
  payout_id: string;
  treasurer_name: string;
  amount: number;
  description: string;
  created_at: string;
}

export interface CollectionAudit {
  payments: AuditPayment[];
  payouts: AuditPayout[];
}

export interface ReportCollectionItem {
  child_id: string;
  child_name: string;
  parent_name: string;
  paid_amount: number;
  required_amount: number;
  remaining_amount: number;
  settled: boolean;
}

export interface ReportCollection {
  type: 'collection_report';
  collection_id: string;
  title: string;
  class_name: string;
  treasurer: string;
  iban: string;
  amount_per_child: number;
  total_children: number;
  expected_total: number;
  total_collected: number;
  total_payouts: number;
  total_invoices: number;
  current_balance: number;
  is_closed: boolean;
  items: ReportCollectionItem[];
}

export interface ReportChildCollection {
  collection_id: string;
  title: string;
  class_name: string;
  required_amount: number;
  paid_amount: number;
  is_settled: boolean;
  is_closed: boolean;
}

export interface ReportChild {
  type: 'child_report';
  child_id: string;
  first_name: string;
  last_name: string;
  birth_date: string;
  parent_name: string;
  total_required: number;
  total_paid: number;
  total_remaining: number;
  collections: ReportChildCollection[];
}

export interface ReportClassCollection {
  id: string;
  title: string;
  amount_per_child: number;
  total_collected: number;
  total_payouts: number;
  total_invoices: number;
  current_balance: number;
  is_closed: boolean;
}

export interface ReportClass {
  type: 'class_report';
  class_id: string;
  class_name: string;
  school_name?: string;
  treasurer: string;
  total_children: number;
  overall_collected: number;
  overall_payouts: number;
  overall_invoices: number;
  overall_balance: number;
  collections: ReportClassCollection[];
}

export interface ChatMessage {
  id: string;
  class_id?: string;
  sender_id: string;
  sender_name?: string;
  recipient_id?: string;
  avatar_url?: string;
  message: string;
  created_at: string;
}

export interface ChatThread {
  user_id: string;
  user_name: string;
  email: string;
  avatar_url?: string;
  last_message?: string;
  last_time?: string;
}

export interface ChatContact {
  user_id: string;
  user_name: string;
  email: string;
  avatar_url?: string;
  relation: string;
}

export interface AdminUser {
  id: string;
  email: string;
  name: string;
  surname: string;
  phone?: string;
  is_blocked: boolean;
  roles: string;
  created_at: string;
}
